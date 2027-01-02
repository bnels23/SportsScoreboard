#!/usr/bin/env python3
"""64x32 LED matrix simulator popup for the Sports Scoreboard.

Modes:
  python matrix_sim.py                 auto-detect ESP32 USB serial and stream frames
  python matrix_sim.py --port COM5     specific serial port
  python matrix_sim.py --host 192.168.1.50   poll http://<host>/api/frame over WiFi
  python matrix_sim.py --self-test     draw a local test card (no ESP32 needed)
  python matrix_sim.py --self-test --headless-check   render once, verify, exit
"""
import argparse
import queue
import sys
import threading
import time
import urllib.request

W, H = 64, 32
PITCH = 12
FRAME_BYTES = W * H * 2
HEADER = bytes([0xAA, 0x55, W, H])

FONT5X7 = {}
_COLS = {
    ' ': [0, 0, 0, 0, 0], '0': [0x3E, 0x51, 0x49, 0x45, 0x3E], '1': [0, 0x42, 0x7F, 0x40, 0],
    '2': [0x72, 0x49, 0x49, 0x49, 0x46], '3': [0x21, 0x41, 0x49, 0x4D, 0x33], '4': [0x18, 0x14, 0x12, 0x7F, 0x10],
    '5': [0x27, 0x45, 0x45, 0x45, 0x39], '6': [0x3C, 0x4A, 0x49, 0x49, 0x31], '7': [0x41, 0x21, 0x11, 0x09, 0x07],
    '8': [0x36, 0x49, 0x49, 0x49, 0x36], '9': [0x46, 0x49, 0x49, 0x29, 0x1E],
    'U': [0x3F, 0x40, 0x40, 0x40, 0x3F], 'N': [0x7F, 0x04, 0x08, 0x10, 0x7F], 'I': [0, 0x41, 0x7F, 0x41, 0],
    'O': [0x3E, 0x41, 0x41, 0x41, 0x3E], 'W': [0x3F, 0x40, 0x38, 0x40, 0x3F], 'A': [0x7C, 0x12, 0x11, 0x12, 0x7C],
    'F': [0x7F, 0x09, 0x09, 0x09, 0x01], 'L': [0x7F, 0x40, 0x40, 0x40, 0x40],
}
_COLS3X5 = {
    'W': [0x1F, 0x08, 0x04, 0x08, 0x1F], 'B': [0x1F, 0x15, 0x0A],
}


def draw_text(px, x, y, text, color, prop=False):
    for i, ch in enumerate(text):
        if ch == ' ':
            x += 3 if prop else 6
            continue
        g = _COLS.get(ch.upper())
        if g:
            if prop:
                nz = [c for c in range(5) if g[c]]
                f, l = (nz[0], nz[-1]) if nz else (0, 1)
                for c in range(f, l + 1):
                    for r in range(7):
                        if g[c] & (1 << r) and 0 <= x + (c - f) < W and 0 <= y + r < H:
                            px[(y + r) * W + x + (c - f)] = color
                x += (l - f + 1) + (1 if i + 1 < len(text) and text[i + 1] != ' ' else 0)
            else:
                for c in range(5):
                    for r in range(7):
                        if g[c] & (1 << r) and 0 <= x + c < W and 0 <= y + r < H:
                            px[(y + r) * W + x + c] = color
                x += 6


def draw_text3x5(px, x, y, text, color):
    for ch in text:
        g = _COLS3X5.get(ch.upper())
        if g:
            for c, col in enumerate(g):
                for r in range(5):
                    if col & (1 << r) and 0 <= x + c < W and 0 <= y + r < H:
                        px[(y + r) * W + x + c] = color
            x += len(g) + 1


def self_test_frame():
    px = [(0, 0, 0)] * (W * H)
    # Two stripes, then two unlit columns before the name. Iowa lost this final.
    for y in range(1, 8):
        px[y * W + 0] = px[y * W + 1] = (80, 7, 120)
        px[y * W + 2] = px[y * W + 3] = (255, 181, 0)
    for y in range(11, 18):
        px[y * W + 0] = px[y * W + 1] = (255, 205, 0)
        px[y * W + 2] = px[y * W + 3] = (40, 40, 40)
    draw_text(px, 6, 1, "UNI", (107, 9, 160), prop=True)
    draw_text(px, 6, 11, "IOWA", (255, 205, 0), prop=True)
    # Winner caret + tabular scores
    for dy in range(3):
        px[(3 + dy) * W + 48] = (56, 238, 124)
    px[4 * W + 49] = (56, 238, 124)
    draw_text(px, 52, 1, "99", (255, 255, 255))
    draw_text(px, 52, 11, "78", (120, 130, 146))
    # Team-blended divider + gold favorite jewel
    for x in range(W):
        t = x / (W - 1)
        px[20 * W + x] = (int(25 * (1 - t) + 48 * t), int(2 * (1 - t) + 39 * t), int(38 * (1 - t)))
    for x, col in ((29, (143, 113, 24)), (30, (230, 184, 34)), (31, (255, 216, 77)),
                   (32, (255, 216, 77)), (33, (230, 184, 34)), (34, (143, 113, 24))):
        px[20 * W + x] = col
    draw_text(px, 1, 23, "FINAL", (56, 238, 124), prop=True)
    draw_text3x5(px, 50, 24, "WBB", (155, 170, 194))
    return px


def decode565(buf):
    px = []
    for i in range(0, FRAME_BYTES, 2):
        v = (buf[i] << 8) | buf[i + 1]
        px.append((((v >> 11) & 31) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3))
    return px


def find_port():
    import serial.tools.list_ports as lp
    for p in lp.comports():
        desc = f"{p.description} {p.hwid}".upper()
        if p.device.upper() == "COM1" and "ACPI" in desc:
            continue
        if any(k in desc for k in ("CP210", "CH340", "CH910", "FTDI", "USB", "SILICON LABS", "ESP", "303A")):
            return p.device
    return None


def push(q, item):
    if q.full():
        try:
            q.get_nowait()
        except Exception:
            pass
    try:
        q.put_nowait(item)
    except Exception:
        pass


def serial_reader(port, q, log_q, stop):
    import serial
    while not stop.is_set():
        try:
            ser = serial.Serial(port, 921600, timeout=0.2)
            ser.reset_input_buffer()
            log_q.put(f"Connected {port}")
        except Exception as e:
            log_q.put(f"Cannot open {port}: {e}")
            time.sleep(1.5)
            continue
        buf = bytearray()
        try:
            while not stop.is_set():
                chunk = ser.read(4096)
                if chunk:
                    buf += chunk
                while True:
                    i = buf.find(HEADER)
                    if i < 0:
                        # keep possible partial header; flush text lines
                        nl = buf.rfind(b"\n")
                        if nl >= 0:
                            for line in bytes(buf[:nl]).decode("utf-8", "replace").splitlines():
                                if line.strip():
                                    log_q.put(line.strip())
                            del buf[: nl + 1]
                        if len(buf) > 8192:
                            del buf[:-4]
                        break
                    if i > 0:
                        for line in bytes(buf[:i]).decode("utf-8", "replace").splitlines():
                            if line.strip():
                                log_q.put(line.strip())
                        del buf[:i]
                    if len(buf) < 4 + FRAME_BYTES:
                        break
                    push(q, decode565(bytes(buf[4:4 + FRAME_BYTES])))
                    del buf[: 4 + FRAME_BYTES]
        except Exception as e:
            log_q.put(f"Serial error: {e}")
            try:
                ser.close()
            except Exception:
                pass
            time.sleep(1.0)


def http_reader(host, q, log_q, stop):
    url = host if host.startswith("http") else f"http://{host}"
    url = url.rstrip("/") + "/api/frame"
    while not stop.is_set():
        try:
            with urllib.request.urlopen(url, timeout=3) as r:
                data = r.read()
            if len(data) == FRAME_BYTES:
                push(q, decode565(data))
        except Exception as e:
            log_q.put(f"HTTP error: {e}")
            time.sleep(1.0)
        time.sleep(0.2)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--host")
    ap.add_argument("--self-test", action="store_true")
    ap.add_argument("--headless-check", action="store_true")
    a = ap.parse_args()

    if a.self_test and a.headless_check:
        px = self_test_frame()
        lit = sum(1 for p in px if p != (0, 0, 0))
        assert lit > 150, lit
        assert len(decode565(bytes(FRAME_BYTES))) == W * H
        import tkinter  # noqa: F401
        print(f"self-test OK: {lit} lit pixels")
        return

    import tkinter as tk
    root = tk.Tk()
    root.title("Sports Scoreboard - 64x32 LED Simulator")
    root.configure(bg="#1b1c20")
    tk.Label(root, text="Sports Scoreboard", bg="#1b1c20", fg="#eaeaea",
             font=("Segoe UI", 20, "bold")).pack(pady=(10, 6))
    cw, ch = W * PITCH, H * PITCH
    cv = tk.Canvas(root, width=cw, height=ch, bg="#050505", highlightthickness=2, highlightbackground="#000")
    cv.pack(padx=18)
    status = tk.Label(root, text="", bg="#1b1c20", fg="#8a8f99", font=("Consolas", 9), anchor="w")
    status.pack(fill="x", padx=18, pady=(6, 0))
    logbox = tk.Label(root, text="", bg="#1b1c20", fg="#6c7280", font=("Consolas", 9), anchor="w", justify="left")
    logbox.pack(fill="x", padx=18, pady=(0, 10))

    r = PITCH * 0.38
    ids = []
    for y in range(H):
        for x in range(W):
            cx, cy = x * PITCH + PITCH / 2, y * PITCH + PITCH / 2
            ids.append(cv.create_oval(cx - r, cy - r, cx + r, cy + r, fill="#171717", outline=""))

    q, log_q, stop = queue.Queue(maxsize=4), queue.Queue(), threading.Event()
    source = "self-test"
    if a.self_test:
        q.put(self_test_frame())
    elif a.host:
        source = f"WiFi {a.host}"
        threading.Thread(target=http_reader, args=(a.host, q, log_q, stop), daemon=True).start()
    else:
        port = a.port or find_port()
        if not port:
            print("No ESP32 serial port found. Use --port COMx, --host <ip>, or --self-test.")
            source = "NO PORT FOUND (use --port / --host / --self-test)"
        else:
            source = f"{port} @ 921600"
            threading.Thread(target=serial_reader, args=(port, q, log_q, stop), daemon=True).start()

    state = {"frames": 0, "t": time.time(), "fps": 0.0, "logs": [], "cur": [None] * (W * H)}

    def tick():
        latest = None
        try:
            while True:
                latest = q.get_nowait()
                state["frames"] += 1
        except queue.Empty:
            pass
        if latest:
            cur = state["cur"]
            for i, c in enumerate(latest):
                if c != cur[i]:
                    cur[i] = c
                    cv.itemconfigure(ids[i], fill="#171717" if c == (0, 0, 0) else "#%02x%02x%02x" % c)
        try:
            while True:
                state["logs"].append(log_q.get_nowait())
        except queue.Empty:
            pass
        state["logs"] = state["logs"][-4:]
        now = time.time()
        if now - state["t"] >= 1.0:
            state["fps"] = state["frames"] / (now - state["t"])
            state["frames"], state["t"] = 0, now
        status.config(text=f"Source: {source}    FPS: {state['fps']:.1f}")
        logbox.config(text="\n".join(state["logs"]) or " ")
        root.after(40, tick)

    root.update_idletasks()
    root.deiconify()
    root.lift()
    root.attributes("-topmost", True)
    root.after(800, lambda: root.attributes("-topmost", False))
    root.protocol("WM_DELETE_WINDOW", lambda: (stop.set(), root.destroy()))
    tick()
    root.mainloop()


if __name__ == "__main__":
    sys.exit(main())
