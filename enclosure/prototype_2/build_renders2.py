"""Prototype 2 concept renders, part 2: issues 4 and 6."""
import os
import sys
import math
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from build_renders import *          # noqa  (re-uses helpers, palette, ge, m3d)
from build_renders import cyl_xx, cyl_y, clip, save, REN, ge, bb, box, cyl_z, hexz, m3d
from render_engine import render, S, add_banner

FX = 84.0
SALMON = "#d08770"


def dt_prism(fx, grow, z0, z1):
    pts = [[fx - ge.FOOT_SLOT_W_BOT / 2 - grow, -0.5 - grow], [fx + ge.FOOT_SLOT_W_BOT / 2 + grow, -0.5 - grow],
           [fx + ge.FOOT_SLOT_W_TOP / 2 + grow, ge.FOOT_SLOT_H + grow], [fx - ge.FOOT_SLOT_W_TOP / 2 - grow, ge.FOOT_SLOT_H + grow]]
    return m3d.Manifold.extrude(m3d.CrossSection([pts]), z1 - z0).translate([0, 0, z0])


def wedge_foot(fx, width=18.0):
    tilt = math.tan(math.radians(ge.FOOT_TILT_DEG))
    z_front, z_back, h_back = -10.0, 58.0, 5.0
    h_front = h_back + (z_back - z_front) * tilt
    pts = [[z_front, -h_front], [z_back, -h_back], [z_back, 0.0], [z_front, 0.0]]
    base = m3d.Manifold.extrude(m3d.CrossSection([pts]), width).translate([0, 0, -width / 2])
    return base.rotate([0, -90, 0]).translate([fx, 0, 0])


# ==============================================================================================
# ISSUE 4 - feet install without removing the back cover
# ==============================================================================================
CAM4 = (0.58, -0.75, 0.72)
WIN4 = (56, 114, -22, 24, -14, 115)


def frame_cover_right(notch=False, fill_slot=False, windows=False):
    fr = ge.build_frames()[1]
    br = ge.build_back_covers()[1]
    if notch:
        br = br - dt_prism(FX, 0.15, 39.5, 46.0)
    if fill_slot:
        fr = fr + (dt_prism(FX, 0.0, 10.0, 41.0) ^ bb(FX - 12, FX + 12, 0.0, 6, 9, 42))
    if windows:
        for z0 in (22.7, 34.7):
            fr = fr - bb(FX - 3.3, FX + 3.3, -1, 8.6, z0, z0 + 2.6)
    return clip(fr, *WIN4), clip(br, *WIN4)


def issue4_before():
    fr, br = frame_cover_right()
    foot = ge.build_tabletop_foot(FX).translate([0, 0, 74.0])
    red = bb(FX - 9.3, FX + 9.3, -0.05, 3.3, 40.95, 44.65)
    specs = [S(fr, C_FR), S(br, C_BR), S(foot, SALMON), S(red, RED, 0.5)]
    arrows = [((FX, -2, 60), (FX, -2, 47), RED)]
    labels = [((FX, 1.5, 44.6), "Solid cover edge blocks slot mouth", RED, (-18, 22)),
              ((FX, -4, 98), "Foot can't slide in unless cover is removed", "#334155", (-12, -22))]
    img, _ = render(specs, CAM4, labels=labels, arrows=arrows, max_edge=4.0, width=1100,
                    legend=[(C_FR, "Frame Right"), (C_BR, "Back Cover Right"), (SALMON, "Foot (Prototype 1)"), (RED, "Blocked slot mouth")])
    save(add_banner(img, "Issue 4 — Prototype 1: back cover closes off the foot slot", RED), "issue4_before.png")


def issue4_optA():
    fr, br = frame_cover_right(notch=True)
    foot = ge.build_tabletop_foot(FX)
    ext = dt_prism(FX, -0.25, 40.4, 44.3)
    foot = foot + ext
    bump = cyl_xx(0.9, FX - 3.5, FX + 3.5, 2.9, 24.0)
    foot_all = (foot + bump).translate([0, 0, 74.0])
    specs = [S(fr, C_FR), S(br, C_BR), S(foot_all, ORANGE, 0.2), S(bump.translate([0, 0, 74.0]), GREEN, 0.5)]
    arrows = [((FX, -2, 60), (FX, -2, 46), GREEN)]
    labels = [((FX, 1.8, 44.6), "Dovetail notch through the cover", GREEN, (-22, 24)),
              ((FX, 2.9, 98.0), "Detent bump clicks into the slot", "#c2410c", (24, 18)),
              ((FX, -4, 102), "Slides straight in — cover stays bolted on", "#047857", (-12, -24))]
    img, _ = render(specs, CAM4, labels=labels, arrows=arrows, max_edge=3.0, width=1100,
                    legend=[(C_FR, "Frame Right"), (C_BR, "Back Cover (notched)"), (ORANGE, "Foot with longer tongue"), (GREEN, "Detent")])
    save(add_banner(img, "Option 4A — Notched cover + long-tongue foot slides in from behind", GREEN), "issue4_optA.png")


def issue4_optB():
    fr, br = frame_cover_right(fill_slot=True, windows=True)
    foot = wedge_foot(FX)
    posts = None
    for z0 in (23.0, 35.0):
        post = bb(FX - 3.0, FX + 3.0, -0.2, 8.0, z0, z0 + 1.8) + bb(FX - 3.0, FX + 3.0, 7.4, 8.8, z0 + (1.8 if z0 < 30 else -0.8), z0 + (2.6 if z0 < 30 else 1.8))
        posts = post if posts is None else posts + post
    foot = (foot + posts).translate([0, -17.0, 0])
    specs = [S(fr, C_FR), S(br, C_BR), S(foot, ORANGE, 0.2)]
    arrows = [((FX, -6, 22), (FX, -1, 26), GREEN)]
    labels = [((FX, 8.8 - 17, 24), "2 flexible snap hooks per foot", "#c2410c", (22, -16)),
              ((FX, 3.0, 24), "Hooks latch in 2 slots in the bottom wall", "#047857", (-30, 18))]
    img, _ = render(specs, (0.7, -0.75, 0.75), labels=labels, arrows=arrows, max_edge=3.0, width=1100,
                    legend=[(C_FR, "Frame Right"), (C_BR, "Back Cover (unchanged)"), (ORANGE, "Snap-on foot")])
    save(add_banner(img, "Option 4B — Snap-on foot pushed up from below (cover never touched)", GREEN), "issue4_optB.png")


def issue4_optC():
    bl, br = ge.build_back_covers()
    covers = {}
    for name, m, fx in (("L", bl, -FX), ("R", br, FX)):
        m = m - bb(fx - 7.5, fx + 7.5, 6.0, 71.0, 42.2, 46.0)
        covers[name] = clip(m, -134, 134, -2, 96, 40, 46)
    pin_y, pin_z = 70.0, 43.4
    folded = bb(FX - 7.0, FX + 7.0, 8.0, pin_y + 1.0, 42.2, 44.6)
    leg = bb(-7.0, 7.0, -62.0, 1.0, -1.2, 1.2)
    leg = leg.rotate([-26.0, 0, 0]).translate([-FX, pin_y, pin_z])
    pin_r = cyl_xx(1.5, FX - 9, FX + 9, pin_y, pin_z)
    pin_l = cyl_xx(1.5, -FX - 9, -FX + 9, pin_y, pin_z)
    specs = [S(covers["L"], C_BL), S(covers["R"], C_BR), S(folded, ORANGE, 0.3), S(leg, ORANGE, 0.3),
             S(pin_r, STEEL, 0.6), S(pin_l, STEEL, 0.6)]
    labels = [((FX, 40, 44.6), "Leg folded flush: wall-mount mode", "#c2410c", (-10, 30)),
              ((-FX, 24, 56), "Leg flipped out: tabletop mode", "#047857", (22, -14)),
              ((-FX, pin_y, pin_z), "1.75 mm filament hinge pin", "#475569", (-28, 22))]
    img, _ = render(specs, (-0.45, 0.55, 1.0), labels=labels, max_edge=9.0, width=1200,
                    legend=[(C_BL, "Back Cover Left"), (C_BR, "Back Cover Right"), (ORANGE, "Fold-out kickstand"), (STEEL, "Hinge pin")])
    save(add_banner(img, "Option 4C — Fold-out kickstands built into the back covers", GREEN), "issue4_optC.png")


# ==============================================================================================
# ISSUE 6 - USB access through the back cover
# ==============================================================================================
def p2_layout():
    """Rotate the breakout 90 deg (USB-C end of the ESP32 faces down, -Y) and rebuild the left cover."""
    ge.BRK_W, ge.BRK_H = 66.0, 63.0
    ge.BRK_CX, ge.BRK_CY = -34.5, 86.5
    ge.BRK_HOLE_DX, ge.BRK_HOLE_DY = 60.6, 58.0
    bl, _ = ge.build_back_covers()
    cx, cy = ge.BRK_CX, ge.BRK_CY
    hw = {}
    hw["Breakout_PCB"] = bb(cx - 33, cx + 33, cy - 31.5, cy + 31.5, 36.4, 38.0)
    hw["Breakout_Terms"] = bb(cx - 30, cx - 22, cy - 26, cy + 26, 27.4, 36.4) + bb(cx + 22, cx + 30, cy - 26, cy + 26, 27.4, 36.4)
    hw["ESP32"] = bb(cx - 14, cx + 14, cy - 25.5, cy + 25.5, 20.9, 36.4)
    hw["USB_C_port"] = bb(cx - 4.5, cx + 4.5, cy - 27.5, cy - 25.5, 19.0, 23.0)
    hub = ge.build_dummy_hardware()
    hw["HUB75_Connector"] = hub["HUB75_Connector"]
    hw["LED_Panel"] = hub["LED_Panel"]
    return bl, hw


def verify_layout(bl, hw):
    fl, fr = ge.build_frames()
    print("== Issue 6 layout collision check (volumes in mm3) ==")
    bad = 0
    items = {k: hw[k] for k in ("Breakout_PCB", "Breakout_Terms", "ESP32", "USB_C_port")}
    others = {"BackCover_Left(P2)": bl, "Frame_Left": fl, "Frame_Right": fr,
              "HUB75_Connector": hw["HUB75_Connector"], "LED_Panel": hw["LED_Panel"]}
    for a, ma in items.items():
        for b, mb in others.items():
            v = (ma ^ mb).volume()
            if v > 0.5:
                bad += 1
                print(f"  COLLISION {a} <-> {b}: {v:.2f}")
    bbx = hw["Breakout_PCB"].bounding_box()
    hub = hw["HUB75_Connector"].bounding_box()
    print(f"  PCB X {bbx[0]:.1f}..{bbx[3]:.1f}  Y {bbx[1]:.1f}..{bbx[4]:.1f}; clear of HUB75 plug by {bbx[0]-hub[3]:.1f} mm")
    print("  RESULT:", "PASS (0 collisions)" if bad == 0 else f"FAIL ({bad})")
    return bad


WIN_X0, WIN_X1, WIN_Y0, WIN_Y1 = -49.5, -19.5, 23.0, 63.0


def usb_plug():
    cx = -34.5
    body = bb(cx - 6.0, cx + 6.0, 36.0, 60.8, 18.5, 24.5)
    cable = cyl_z(2.6, 36.0, cx, 41.0, 24.0)
    return body, cable


CAM6 = (0.40, 0.55, 1.0)
CLIP6 = (-136, 2, -2, 100, 30, 70)


def _hw_vis(hw, keys=("Breakout_PCB", "Breakout_Terms", "ESP32")):
    cols = {"Breakout_PCB": "#1e293b", "Breakout_Terms": "#22c55e", "ESP32": SKY}
    return [S(hw[k], cols[k]) for k in keys]


def issue6_before():
    # P1 geometry, looked at from inside (panel removed) with the breakout in place
    ge.BRK_W, ge.BRK_H, ge.BRK_CX, ge.BRK_CY, ge.BRK_HOLE_DX, ge.BRK_HOLE_DY = 63.0, 66.0, -34.5, 66.0, 58.0, 60.6
    bl, _ = ge.build_back_covers()
    hw = ge.build_dummy_hardware()
    specs = [S(clip(bl, -134, 2, -2, 140, 0, 46), C_BL),
             S(hw["Breakout_PCB"], "#1e293b"), S(hw["Breakout_Terms"], "#22c55e"), S(hw["ESP32_On_Breakout"], SKY)]
    labels = [((-34.5, 66, 20.9), "ESP32 + USB-C port: no opening anywhere in the cover", RED, (-6, -44)),
              ((-120, 20, 41), "Solid back plate (only vents + keyholes)", "#334155", (0, -22))]
    img, _ = render(specs, (-0.35, 0.55, -1.0), labels=labels, max_edge=9.0, width=1200,
                    legend=[(C_BL, "Back Cover Left (inside view)"), ("#1e293b", "Breakout PCB"), ("#22c55e", "Terminals"), (SKY, "ESP32")])
    save(add_banner(img, "Issue 6 — Prototype 1: nothing lets you reach the ESP32 USB-C port", RED), "issue6_before.png")


def _window(m):
    return m - bb(WIN_X0, WIN_X1, WIN_Y0, WIN_Y1, 40.0, 46.0)


def issue6_optA(bl, hw):
    cov = _window(bl) - bb(WIN_X0 - 0.8, WIN_X1 + 0.8, WIN_Y0 - 0.8, WIN_Y1 + 0.8, 43.4, 46.0) - cyl_z(3.5, 3.0, -34.5, WIN_Y0 - 1.2, 43.0)
    cap = bb(WIN_X0 - 0.5, WIN_X1 + 0.5, WIN_Y0 - 0.5, WIN_Y1 + 0.5, 43.4, 44.6)
    cap = cap - cyl_z(3.5, 3.0, -34.5, WIN_Y0 - 1.2, 43.0)
    for xs, sgn in ((WIN_X0, -1), (WIN_X1, 1)):
        xi = xs + (0.2 if sgn < 0 else -1.4)
        cap = cap + bb(xi, xi + 1.2, 36.0, 50.0, 39.4, 43.4) + bb(xi if sgn > 0 else xi - 0.0, xi + 1.2, 36.0, 50.0, 39.4, 41.0)
        cap = cap + (bb(xs - 0.6, xs + 0.6, 36.0, 50.0, 39.4, 41.0) if True else cap)
    cap = cap.translate([-38.0, 0.0, 10.0])
    body, cable = usb_plug()
    specs = [S(clip(cov, *CLIP6), C_BL), S(cap, ORANGE, 0.4), S(body, STEEL, 0.2), S(cable, "#0ea5e9", 0.2)] + \
           _hw_vis(hw) + [S(hw["USB_C_port"], "#e2e8f0", 0.1)]
    arrows = [((-54.0, 43, 52), (-38.0, 43, 45), GREEN)]
    labels = [((-72.5, 46, 54.6), "Snap-in cover (pops off flush)", "#c2410c", (-8, 28)),
              ((-72.5, 22.6, 53.6), "Pry notch", "#475569", (-8, -18)),
              ((-34.5, 45, 34), "USB-C plug reaches ESP32 port", "#0369a1", (24, -18))]
    img, _ = render(specs, CAM6, labels=labels, arrows=arrows, max_edge=6.0, width=1200,
                    legend=[(C_BL, "Back Cover Left"), (ORANGE, "Snap-fit hatch"), (STEEL, "USB-C plug"), (SKY, "ESP32")])
    save(add_banner(img, "Option 6A — Removable snap-in hatch over the USB-C port", GREEN), "issue6_optA.png")


def issue6_optB(bl, hw):
    cov = _window(bl)
    cov = cov - bb(-85.0, -17.5, 22.0, 64.0, 43.6, 46.0) - bb(-85.0, -17.5, 20.4, 65.6, 42.4, 43.6)
    s = -24.0
    top = bb(-50.5 + s, -18.5 + s, 22.3, 63.7, 43.6, 44.6)
    foot = bb(-50.0 + s, -19.0 + s, 20.9, 65.1, 42.5, 43.6)
    for gx in (-40.5 + s * 0 - 6 + 0, -34.5, -28.5):
        pass
    sh = top + foot
    for gx in (-6.0, 0.0, 6.0):
        sh = sh - bb(-34.5 + s - 0.6 + gx, -34.5 + s + 0.6 + gx, 28.0, 58.0, 44.0, 44.7)
    body, cable = usb_plug()
    specs = [S(clip(cov, *CLIP6), C_BL), S(sh, ORANGE, 0.4), S(body, STEEL, 0.2), S(cable, "#0ea5e9", 0.2)] + \
           _hw_vis(hw) + [S(hw["USB_C_port"], "#e2e8f0", 0.1)]
    arrows = [((-52, 43, 46), (-72, 43, 46), GREEN)]
    labels = [((-52 + s * 0.5, 48, 44.6), "Thumb-ribbed shutter (slides sideways)", "#c2410c", (-10, 28)),
              ((-76, 22.3, 43.8), "T-slot track keeps it captive", "#475569", (-4, -22)),
              ((-34.5, 45, 34), "Port open for plugging in", "#0369a1", (22, -16))]
    img, _ = render(specs, CAM6, labels=labels, arrows=arrows, max_edge=6.0, width=1200,
                    legend=[(C_BL, "Back Cover Left"), (ORANGE, "Sliding shutter"), (STEEL, "USB-C plug"), (SKY, "ESP32")])
    save(add_banner(img, "Option 6B — Captive sliding shutter (never comes off, flush when closed)", GREEN), "issue6_optB.png")


def issue6_optC(bl, hw):
    cov = _window(bl) - bb(WIN_X0 - 0.8, WIN_X1 + 0.8, WIN_Y0 - 0.8, WIN_Y1 + 0.8, 43.0, 46.0) - bb(-52.6, -50.0, 22.2, 63.8, 42.0, 46.0)
    cov = cov - cyl_z(3.2, 3.0, WIN_X1 + 0.4, 43.0, 43.0)
    xh, zh = -51.2, 43.4
    leaf = bb(1.2, 32.2, -20.5, 20.5, -0.4, 1.2)
    for yc, w in ((-17.0, 6.0), (0.0, 8.0), (17.0, 6.0)):
        leaf = leaf + cyl_y(1.75, yc - w / 2, yc + w / 2, 0.0, 0.0) + bb(0.0, 1.4, yc - w / 2, yc + w / 2, -1.2, 1.2)
    leaf = leaf + bb(29.6, 31.2, -8.0, 8.0, -3.1, -0.4) + bb(31.2, 32.0, -8.0, 8.0, -3.1, -2.3)
    door = leaf.rotate([0, -100.0, 0]).translate([xh, 43.0, zh])
    pin = cyl_y(0.9, 22.0, 64.0, 0.0, 0.0).translate([xh, 0.0, zh])
    body, cable = usb_plug()
    specs = [S(clip(cov, *CLIP6), C_BL), S(door, ORANGE, 0.4), S(pin, BRASS, 0.6), S(body, STEEL, 0.2), S(cable, "#0ea5e9", 0.2)] + \
           _hw_vis(hw) + [S(hw["USB_C_port"], "#e2e8f0", 0.1)]
    labels = [((-46, 56, 66), "Door swings open 100° on filament hinge", "#c2410c", (24, 24)),
              ((xh, 34, zh), "1.75 mm filament pin", "#b45309", (-30, 12)),
              ((-19.0, 43, 43.0), "Snap latch + thumb notch", "#475569", (22, -18))]
    img, _ = render(specs, CAM6, labels=labels, max_edge=6.0, width=1200,
                    legend=[(C_BL, "Back Cover Left"), (ORANGE, "Hinged door"), (BRASS, "Hinge pin"), (STEEL, "USB-C plug")])
    save(add_banner(img, "Option 6C — Hinged flip-open door with snap latch", GREEN), "issue6_optC.png")


if __name__ == "__main__":
    which = sys.argv[1:] or ["4", "6"]
    if "4" in which:
        issue4_before(); issue4_optA(); issue4_optB(); issue4_optC()
    if "6" in which:
        issue6_before()
        bl, hw = p2_layout()
        verify_layout(bl, hw)
        issue6_optA(bl, hw); issue6_optB(bl, hw); issue6_optC(bl, hw)
