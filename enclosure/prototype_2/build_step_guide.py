"""
Generate a high-craft, minimalist, step-by-step illustrated HTML Assembly Guide (Rev 3)
Updated for:
  - 63 x 66 mm ESP32 30-Pin Screw-Terminal Breakout Board mounted on BackCover_Left (zero soldering!)
  - Upgraded Barrel_Clamp with integrated rear locking tab + open-bottom wire arch

Outputs:
  - enclosure/output/renders/step_01.png .. step_07.png
  - enclosure/SportsScoreboard_Assembly_Guide.html
"""

import os
import sys
import math
import base64
import numpy as np
import trimesh
from PIL import Image, ImageChops
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, BASE_DIR)
import generate_enclosure as ge

RENDER_DIR = os.path.join(BASE_DIR, "output", "renders")
OUT_HTML = os.path.join(BASE_DIR, "SportsScoreboard_Assembly_Guide.html")


def to_disp(m):
    tm = ge.manifold_to_trimesh(m)
    v = tm.vertices.copy()
    tm.vertices = np.column_stack([v[:, 0], v[:, 2], v[:, 1]])
    return tm


def shift_disp(tm, dx=0.0, dy=0.0, dz=0.0):
    t = tm.copy()
    t.apply_translation([dx, dz, dy])
    return t


def render_step_image(mesh_specs, out_path, elev=22, azim=-52, zoom_pad=8.0, figsize=(8.2, 5.2)):
    el, az = math.radians(elev), math.radians(azim)
    cam_dir = np.array([math.cos(el) * math.cos(az), math.cos(el) * math.sin(az), math.sin(el)])
    key = np.array([0.45, -0.60, 0.72]); key /= np.linalg.norm(key)
    fill = np.array([-0.55, 0.35, 0.45]); fill /= np.linalg.norm(fill)
    rim = np.array([0.10, 0.75, 0.35]); rim /= np.linalg.norm(rim)

    all_tris, all_fcolors, all_verts = [], [], []
    for tm, color in mesh_specs:
        verts, faces = trimesh.remesh.subdivide_to_size(tm.vertices, tm.faces, max_edge=10.0, max_iter=6)
        all_verts.append(verts)
        tris = verts[faces]
        normals = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
        norms = np.linalg.norm(normals, axis=1, keepdims=True)
        normals = np.divide(normals, norms, out=np.zeros_like(normals), where=norms > 1e-9)

        vis = (normals @ cam_dir) > -0.01
        if not np.any(vis):
            continue
        tris, normals = tris[vis], normals[vis]

        shade = np.clip(0.42 + 0.42 * np.clip(normals @ key, 0.0, 1.0)
                        + 0.18 * np.clip(normals @ fill, 0.0, 1.0)
                        + 0.10 * np.clip(normals @ rim, 0.0, 1.0), 0.30, 1.0)
        rgb = np.array(matplotlib.colors.to_rgb(color))
        fc = np.ones((len(tris), 4))
        fc[:, :3] = rgb[None, :] * shade[:, None]
        all_tris.append(tris)
        all_fcolors.append(fc)

    fig = plt.figure(figsize=figsize, dpi=200, facecolor="#ffffff")
    ax = fig.add_subplot(111, projection="3d", facecolor="#ffffff")
    poly = Poly3DCollection(np.concatenate(all_tris), facecolors=np.concatenate(all_fcolors),
                            edgecolors="none", antialiaseds=False)
    ax.add_collection3d(poly)

    pts = np.vstack(all_verts)
    mins, maxs = pts.min(axis=0) - zoom_pad, pts.max(axis=0) + zoom_pad
    c = (mins + maxs) / 2.0
    spans = maxs - mins
    half = max(spans[0], spans[1], spans[2]) * 0.46
    ax.set_xlim(c[0] - half, c[0] + half)
    ax.set_ylim(c[1] - half, c[1] + half)
    ax.set_zlim(c[2] - half, c[2] + half)
    ax.view_init(elev=elev, azim=azim)
    ax.set_axis_off()
    plt.subplots_adjust(left=0, right=1, top=1, bottom=0)
    plt.savefig(out_path, dpi=200, facecolor="#ffffff", bbox_inches="tight", pad_inches=0.05)
    plt.close(fig)

    im = Image.open(out_path).convert("RGB")
    bg = Image.new("RGB", im.size, (255, 255, 255))
    diff = ImageChops.difference(im, bg)
    bbox = diff.getbbox()
    if bbox:
        crop = im.crop(bbox)
        cw, ch = crop.size
        pad = 36
        tw = max(cw + 2 * pad, int((ch + 2 * pad) * 1.38))
        th = max(ch + 2 * pad, int(tw / 1.48))
        canvas = Image.new("RGB", (tw, th), (255, 255, 255))
        canvas.paste(crop, ((tw - cw) // 2, (th - ch) // 2))
        canvas.save(out_path, optimize=True)


def render_all_steps():
    os.makedirs(RENDER_DIR, exist_ok=True)
    fl, fr = ge.build_frames()
    bl, br = ge.build_back_covers()
    m = {
        "Frame_Left":  to_disp(fl),
        "Frame_Right": to_disp(fr),
        "Back_Left":   to_disp(bl),
        "Back_Right":  to_disp(br),
        "Splice_Bot":  to_disp(ge.build_splice_plate(ge.SPLICE_YS[0])),
        "Splice_Top":  to_disp(ge.build_splice_plate(ge.SPLICE_YS[1])),
        "Foot_Left":   to_disp(ge.build_tabletop_foot(-ge.FOOT_X)),
        "Foot_Right":  to_disp(ge.build_tabletop_foot(ge.FOOT_X)),
        "Clamp":       to_disp(ge.build_barrel_clamp()),
        "Pin_1":       to_disp(ge.build_alignment_pin(ge.SPLICE_YS[0])),
        "Pin_2":       to_disp(ge.build_alignment_pin(ge.SPLICE_YS[1])),
    }
    hw = {k: to_disp(v) for k, v in ge.build_dummy_hardware().items()}

    SLATE     = "#b8c4d4"
    SLATE_DK  = "#94a3b8"
    ACTIVE    = "#2563eb"
    ACTIVE_LT = "#3b82f6"
    ACCENT    = "#f97316"
    PANEL     = "#1f2937"
    HUB_GOLD  = "#eab308"
    PCB_DARK  = "#1e293b"
    ESP_BLUE  = "#0ea5e9"
    BJ_BLACK  = "#27272a"
    GREEN     = "#22c55e"

    # STEP 1: Join Frame_Left + Frame_Right with Alignment Pins + Vertical Splice Plates (Proto 2 Fix 1A)
    render_step_image([
        (shift_disp(m["Frame_Left"],  dx=-18), SLATE_DK),
        (shift_disp(m["Frame_Right"], dx= 18), ACTIVE),
        (m["Pin_1"], ACCENT),
        (m["Pin_2"], ACCENT),
        (shift_disp(m["Splice_Bot"], dz=26), GREEN),
        (shift_disp(m["Splice_Top"], dz=26), GREEN),
    ], os.path.join(RENDER_DIR, "step_01.png"), elev=24, azim=128, zoom_pad=4.0)

    # STEP 2: Drop LED Panel into Joined Frame
    render_step_image([
        (m["Frame_Left"],  SLATE_DK),
        (m["Frame_Right"], SLATE),
        (shift_disp(hw["LED_Panel"],       dz=56), PANEL),
        (shift_disp(hw["HUB75_Connector"], dz=56), HUB_GOLD),
    ], os.path.join(RENDER_DIR, "step_02.png"), elev=22, azim=126, zoom_pad=4.0)

    # STEP 3: Seat & Lock Barrel Jack with Upgraded Rear-Tab Clamp
    render_step_image([
        (m["Frame_Right"], SLATE),
        (shift_disp(hw["Barrel_Jack_Body"],  dz=16), BJ_BLACK),
        (shift_disp(hw["Barrel_Jack_Green"], dz=16), GREEN),
        (shift_disp(m["Clamp"],              dz=46), ACCENT),
    ], os.path.join(RENDER_DIR, "step_03.png"), elev=26, azim=142, zoom_pad=4.0)

    # STEP 4: Bolt 63x66 mm ESP32 Breakout Board onto BackCover_Left standoffs
    render_step_image([
        (m["Back_Left"], SLATE),
        (shift_disp(hw["Breakout_PCB"],      dz=-26), PCB_DARK),
        (shift_disp(hw["Breakout_Terms"],    dz=-26), GREEN),
        (shift_disp(hw["ESP32_On_Breakout"], dz=-26), ESP_BLUE),
    ], os.path.join(RENDER_DIR, "step_04.png"), elev=24, azim=-46, zoom_pad=4.0)

    # STEP 5: Open-Book Wiring & Power Test (shows HUB75 plug clear of Breakout Board!)
    render_step_image([
        (m["Frame_Left"],  SLATE_DK),
        (m["Frame_Right"], SLATE),
        (hw["LED_Panel"],  PANEL),
        (hw["HUB75_Connector"],   HUB_GOLD),
        (hw["Barrel_Jack_Body"],  BJ_BLACK),
        (hw["Barrel_Jack_Green"], GREEN),
        (m["Clamp"],              ACCENT),
        (shift_disp(m["Back_Left"],          dx=-158, dz=18), SLATE),
        (shift_disp(hw["Breakout_PCB"],      dx=-158, dz=18), PCB_DARK),
        (shift_disp(hw["Breakout_Terms"],    dx=-158, dz=18), GREEN),
        (shift_disp(hw["ESP32_On_Breakout"], dx=-158, dz=18), ESP_BLUE),
    ], os.path.join(RENDER_DIR, "step_05.png"), elev=24, azim=122, zoom_pad=4.0)

    # STEP 6: Close Back Covers with 8x M3x10 Flat-Head Screws
    render_step_image([
        (m["Frame_Left"],  SLATE_DK),
        (m["Frame_Right"], SLATE),
        (hw["LED_Panel"],  PANEL),
        (shift_disp(m["Back_Left"],  dz=40), ACTIVE),
        (shift_disp(m["Back_Right"], dz=40), ACTIVE_LT),
    ], os.path.join(RENDER_DIR, "step_06.png"), elev=20, azim=124, zoom_pad=4.0)

    # STEP 7: Slide On Tabletop Feet (Finished Scoreboard)
    render_step_image([
        (m["Frame_Left"],  SLATE_DK),
        (m["Frame_Right"], SLATE),
        (m["Back_Left"],   SLATE_DK),
        (m["Back_Right"],  SLATE),
        (hw["LED_Panel"],  PANEL),
        (shift_disp(m["Foot_Left"],  dy=-18, dz=14), ACCENT),
        (shift_disp(m["Foot_Right"], dy=-18, dz=14), ACCENT),
    ], os.path.join(RENDER_DIR, "step_07.png"), elev=18, azim=-56, zoom_pad=4.0)

    print("Rendered all 7 Prototype 2 custom step illustrations.")


def b64(name: str) -> str:
    with open(os.path.join(RENDER_DIR, name), "rb") as f:
        return "data:image/png;base64," + base64.b64encode(f.read()).decode("ascii")


def build_html():
    s = [b64(f"step_0{i}.png") for i in range(1, 8)]

    html = f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8" />
<meta name="viewport" content="width=device-width, initial-scale=1.0" />
<title>Sports Scoreboard — Assembly Guide</title>
<style>
  :root {{
    --bg: #f6f7f9;
    --card: #ffffff;
    --ink: #111827;
    --muted: #64748b;
    --line: #e5e7eb;
    --blue: #2563eb;
    --green: #16a34a;
    --red: #dc2626;
  }}

  * {{ box-sizing: border-box; }}
  body {{
    margin: 0;
    background: var(--bg);
    color: var(--ink);
    font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Inter, Roboto, Helvetica, Arial, sans-serif;
    -webkit-font-smoothing: antialiased;
    line-height: 1.5;
  }}

  .topbar {{
    position: sticky;
    top: 0;
    z-index: 30;
    background: rgba(255, 255, 255, 0.92);
    backdrop-filter: blur(10px);
    border-bottom: 1px solid var(--line);
  }}
  .topbar-inner {{
    max-width: 960px;
    margin: 0 auto;
    padding: 14px 24px;
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 16px;
  }}
  .brand {{
    display: flex;
    align-items: baseline;
    gap: 10px;
  }}
  .brand h1 {{
    margin: 0;
    font-size: 1.08rem;
    font-weight: 800;
    letter-spacing: -0.02em;
  }}
  .brand span {{
    font-size: 0.84rem;
    color: var(--muted);
    font-weight: 500;
  }}
  .controls {{
    display: flex;
    align-items: center;
    gap: 12px;
  }}
  .progress-wrap {{
    display: flex;
    align-items: center;
    gap: 8px;
    font-size: 0.82rem;
    font-weight: 700;
    color: var(--muted);
  }}
  .bar {{
    width: 96px;
    height: 6px;
    background: var(--line);
    border-radius: 999px;
    overflow: hidden;
  }}
  .bar-fill {{
    height: 100%;
    width: 0%;
    background: var(--ink);
    border-radius: 999px;
    transition: width 0.25s ease;
  }}
  .print-btn {{
    appearance: none;
    border: 1px solid var(--line);
    background: #fff;
    color: var(--ink);
    padding: 6px 12px;
    border-radius: 8px;
    font-size: 0.82rem;
    font-weight: 600;
    cursor: pointer;
  }}
  .print-btn:hover {{ background: #f1f5f9; }}

  main {{
    max-width: 960px;
    margin: 0 auto;
    padding: 28px 24px 64px;
  }}

  .prep {{
    background: var(--card);
    border: 1px solid var(--line);
    border-radius: 16px;
    padding: 22px 26px;
    margin-bottom: 24px;
  }}
  .prep-title {{
    font-size: 0.76rem;
    font-weight: 800;
    letter-spacing: 0.08em;
    text-transform: uppercase;
    color: var(--muted);
    margin: 0 0 14px;
  }}
  .prep-grid {{
    display: grid;
    grid-template-columns: repeat(4, 1fr);
    gap: 14px;
  }}
  @media (max-width: 720px) {{
    .prep-grid {{ grid-template-columns: repeat(2, 1fr); }}
  }}
  .prep-item {{
    padding: 12px 14px;
    background: var(--bg);
    border-radius: 10px;
  }}
  .prep-item .qty {{ font-size: 1.15rem; font-weight: 800; letter-spacing: -0.02em; }}
  .prep-item .name {{ font-size: 0.86rem; font-weight: 600; margin-top: 2px; }}
  .prep-item .note {{ font-size: 0.77rem; color: var(--muted); margin-top: 2px; }}

  .step {{
    background: var(--card);
    border: 1px solid var(--line);
    border-radius: 18px;
    margin-bottom: 24px;
    overflow: hidden;
    display: grid;
    grid-template-columns: 1.12fr 1fr;
    transition: border-color 0.2s;
  }}
  @media (max-width: 780px) {{
    .step {{ grid-template-columns: 1fr; }}
  }}
  .step.done {{ border-color: #bbf7d0; }}
  .step.done .step-visual img {{ opacity: 0.78; }}

  .step-visual {{
    background: #ffffff;
    border-right: 1px solid var(--line);
    padding: 18px;
    display: flex;
    align-items: center;
    justify-content: center;
  }}
  @media (max-width: 780px) {{
    .step-visual {{ border-right: none; border-bottom: 1px solid var(--line); }}
  }}
  .step-visual img {{
    width: 100%;
    max-width: 460px;
    height: auto;
    display: block;
    transition: opacity 0.2s;
  }}

  .step-info {{
    padding: 26px 28px;
    display: flex;
    flex-direction: column;
    justify-content: space-between;
    gap: 16px;
  }}
  .step-top {{
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 10px;
  }}
  .step-num {{
    font-size: 2.1rem;
    font-weight: 900;
    letter-spacing: -0.04em;
    line-height: 1;
  }}
  .parts-pill {{
    font-size: 0.76rem;
    font-weight: 700;
    color: #334155;
    background: var(--bg);
    border: 1px solid var(--line);
    padding: 5px 11px;
    border-radius: 999px;
  }}
  .step h2 {{
    margin: 10px 0 10px;
    font-size: 1.24rem;
    font-weight: 800;
    letter-spacing: -0.02em;
  }}
  .step ol {{
    margin: 0;
    padding-left: 18px;
    color: #334155;
    font-size: 0.93rem;
  }}
  .step li {{ margin-bottom: 8px; }}
  .step li:last-child {{ margin-bottom: 0; }}
  .step strong {{ color: var(--ink); }}

  .warn-line {{
    margin-top: 12px;
    padding: 9px 12px;
    background: #fef2f2;
    border-left: 3px solid var(--red);
    border-radius: 6px;
    font-size: 0.84rem;
    color: #991b1b;
    font-weight: 600;
  }}

  .mini-wire {{
    margin-top: 10px;
    background: var(--bg);
    border: 1px solid var(--line);
    border-radius: 10px;
    padding: 10px 12px;
    font-size: 0.82rem;
  }}
  .mini-wire .row {{
    display: flex;
    justify-content: space-between;
    padding: 3px 0;
    border-bottom: 1px dashed #dde2ea;
  }}
  .mini-wire .row:last-child {{ border-bottom: none; }}
  .dot {{
    display: inline-block;
    width: 8px;
    height: 8px;
    border-radius: 50%;
    margin-right: 6px;
    vertical-align: middle;
  }}

  .pin-grid {{
    margin-top: 10px;
    display: grid;
    grid-template-columns: repeat(2, 1fr);
    gap: 5px 10px;
    background: var(--bg);
    border: 1px solid var(--line);
    border-radius: 10px;
    padding: 10px 12px;
    font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace;
    font-size: 0.8rem;
  }}
  .pin-grid div {{
    display: flex;
    justify-content: space-between;
    padding: 2px 4px;
  }}
  .pin-grid span.sig {{ font-weight: 800; color: var(--ink); }}
  .pin-grid span.io  {{ color: var(--blue); font-weight: 700; }}

  .done-toggle {{
    display: inline-flex;
    align-items: center;
    gap: 8px;
    font-size: 0.84rem;
    font-weight: 700;
    color: var(--muted);
    cursor: pointer;
    user-select: none;
    padding-top: 10px;
    border-top: 1px solid var(--line);
  }}
  .done-toggle input {{
    width: 17px;
    height: 17px;
    accent-color: var(--green);
    cursor: pointer;
  }}
  .step.done .done-toggle {{ color: var(--green); }}

  footer {{
    text-align: center;
    font-size: 0.8rem;
    color: var(--muted);
    margin-top: 8px;
  }}

  @media print {{
    .topbar {{ display: none; }}
    body {{ background: #fff; }}
    main {{ padding: 0; max-width: 100%; }}
    .step, .prep {{ break-inside: avoid; page-break-inside: avoid; }}
    .done-toggle {{ display: none; }}
  }}
</style>
</head>
<body>

<header class="topbar">
  <div class="topbar-inner">
    <div class="brand">
      <h1>Sports Scoreboard</h1>
      <span>Assembly Guide · Prototype 2 (All 5 Mechanical Fixes)</span>
    </div>
    <div class="controls">
      <div class="progress-wrap">
        <div class="bar"><div class="bar-fill" id="barFill"></div></div>
        <span id="barText">0 / 7</span>
      </div>
      <button class="print-btn" onclick="window.print()">Print</button>
    </div>
  </div>
</header>

<main>

  <!-- Minimal Hardware Strip -->
  <section class="prep">
    <p class="prep-title">Before You Start — Hardware Needed (Zero Soldering!)</p>
    <div class="prep-grid">
      <div class="prep-item">
        <div class="qty">14×</div>
        <div class="name">M3 × 10 Flat-Head</div>
        <div class="note">Back covers (8) · Splice plates (4) · Clamp (2)</div>
      </div>
      <div class="prep-item">
        <div class="qty">4×</div>
        <div class="name">M3 × 12 Flat-Head</div>
        <div class="note">ESP32 breakout board (sit flush)</div>
      </div>
      <div class="prep-item">
        <div class="qty">18×</div>
        <div class="name">M3 Hex Nuts</div>
        <div class="note">14 in support-free frame slots + 4 on breakout</div>
      </div>
      <div class="prep-item">
        <div class="qty">11</div>
        <div class="name">Printed PLA Parts</div>
        <div class="note">4 Bambu P1S beds (~8h 08m, 305g PLA)</div>
      </div>
    </div>
  </section>

  <!-- STEP 01 -->
  <article class="step" data-step="1">
    <div class="step-visual">
      <img src="{s[0]}" alt="Step 1: Join Left and Right Frame Halves" />
    </div>
    <div class="step-info">
      <div>
        <div class="step-top">
          <div class="step-num">01</div>
          <div class="parts-pill">2× Pins · 2× Splice Plates · 4× M3×10 Flat · 14× M3 Nuts</div>
        </div>
        <h2>Prep &amp; Join the Front Frame</h2>
        <ol>
          <li>Peel the Tree supports off the open undersides of <strong>Frame Left</strong> and <strong>Frame Right</strong> (zero supports print inside any nut slot!).</li>
          <li>Slide <strong>14× M3 hex nuts</strong> into the flared, support-free pockets: 8 perimeter bosses (the corner by the power jack is now completely clear), 4 center splice bosses, and 2 barrel-clamp lugs.</li>
          <li>Insert both <strong>Alignment Pins</strong>, press the frame halves together, drop <strong>Splice Plate Top</strong> &amp; <strong>Splice Plate Bottom</strong> into the rear pockets, and tighten <strong>4× M3×10 flat-head screws</strong> straight down from above.</li>
        </ol>
      </div>
      <label class="done-toggle"><input type="checkbox" data-id="s1" /> Mark step complete</label>
    </div>
  </article>

  <!-- STEP 02 -->
  <article class="step" data-step="2">
    <div class="step-visual">
      <img src="{s[1]}" alt="Step 2: Seat LED Panel" />
    </div>
    <div class="step-info">
      <div>
        <div class="step-top">
          <div class="step-num">02</div>
          <div class="parts-pill">Waveshare P4 64×32 Panel</div>
        </div>
        <h2>Drop In the LED Panel</h2>
        <ol>
          <li>Lay the joined frame <strong>face-down on a soft towel</strong>.</li>
          <li>Verify the panel arrow points <strong>up</strong> (HUB75 <strong>IN</strong> connector sits on the left-center side when viewed from behind).</li>
          <li>Lower the panel straight into the recess until it rests flat against the front bezel lip.</li>
        </ol>
      </div>
      <label class="done-toggle"><input type="checkbox" data-id="s2" /> Mark step complete</label>
    </div>
  </article>

  <!-- STEP 03 -->
  <article class="step" data-step="3">
    <div class="step-visual">
      <img src="{s[2]}" alt="Step 3: Wire and Lock Barrel Jack" />
    </div>
    <div class="step-info">
      <div>
        <div class="step-top">
          <div class="step-num">03</div>
          <div class="parts-pill">Countersunk Barrel Clamp · 2× M3×10 Flat</div>
        </div>
        <h2>Wire &amp; Lock the Barrel Jack</h2>
        <ol>
          <li>Clamp both red (+5V) and both black (GND) leads into the green screw terminal:</li>
        </ol>
        <div class="mini-wire">
          <div class="row"><span><span class="dot" style="background:#dc2626"></span><strong>Terminal (+)</strong></span><span>Panel Red + Breakout <code>VIN</code></span></div>
          <div class="row"><span><span class="dot" style="background:#111827"></span><strong>Terminal (−)</strong></span><span>Panel Black + Breakout <code>GND</code></span></div>
        </div>
        <ol start="2" style="margin-top:10px">
          <li>Seat the barrel nose into the raised side-wall hole, then drop the countersunk <strong>Barrel Clamp</strong> straight down over the wires so its rear locking tab fills the gap behind the green block. Tighten <strong>2× M3×10 flat-head screws</strong> completely flush.</li>
        </ol>
      </div>
      <label class="done-toggle"><input type="checkbox" data-id="s3" /> Mark step complete</label>
    </div>
  </article>

  <!-- STEP 04 -->
  <article class="step" data-step="4">
    <div class="step-visual">
      <img src="{s[3]}" alt="Step 4: Mount ESP32 Breakout Board on BackCover_Left" />
    </div>
    <div class="step-info">
      <div>
        <div class="step-top">
          <div class="step-num">04</div>
          <div class="parts-pill">63×66 Breakout · 4× M3×12 Flat + 4× Nuts</div>
        </div>
        <h2>Mount &amp; Wire the ESP32 Breakout</h2>
        <ol>
          <li>Bolt the <strong>63×66 mm ESP32 breakout board</strong> onto the 4 raised standoffs on <strong>Back Cover Left</strong> using <strong>4× M3×12 flat-head screws</strong> from the outside and <strong>4× M3 nuts</strong> inside. Plug in your 30-pin ESP32.</li>
          <li>Cut the far end off the HUB75 ribbon cable (keep the panel plug intact!), strip 5 mm of each wire, and screw directly into the labeled green terminals:</li>
        </ol>
        <div class="pin-grid">
          <div><span class="sig">R1</span><span class="io">D25</span></div>
          <div><span class="sig">A</span><span class="io">D23</span></div>
          <div><span class="sig">G1</span><span class="io">D26</span></div>
          <div><span class="sig">B</span><span class="io">D22</span></div>
          <div><span class="sig">B1</span><span class="io">D27</span></div>
          <div><span class="sig">C</span><span class="io">D21</span></div>
          <div><span class="sig">R2</span><span class="io">D14</span></div>
          <div><span class="sig">D</span><span class="io">D19</span></div>
          <div><span class="sig">G2</span><span class="io">D13</span></div>
          <div><span class="sig">CLK</span><span class="io">D18</span></div>
          <div><span class="sig">B2</span><span class="io">D33</span></div>
          <div><span class="sig">LAT</span><span class="io">D4</span></div>
          <div><span class="sig">GND</span><span class="io">GND</span></div>
          <div><span class="sig">OE</span><span class="io">D32</span></div>
        </div>
      </div>
      <label class="done-toggle"><input type="checkbox" data-id="s4" /> Mark step complete</label>
    </div>
  </article>

  <!-- STEP 05 -->
  <article class="step" data-step="5">
    <div class="step-visual">
      <img src="{s[4]}" alt="Step 5: Plug In and Power Test" />
    </div>
    <div class="step-info">
      <div>
        <div class="step-top">
          <div class="step-num">05</div>
          <div class="parts-pill">5V 4A Power Supply</div>
        </div>
        <h2>Plug In &amp; Quick Power Test</h2>
        <ol>
          <li>Screw the red &amp; black power leads from Step 3 into the breakout board's <code>VIN</code> and <code>GND</code> terminals.</li>
          <li>Plug the HUB75 ribbon cable into the panel's <strong>IN</strong> port (sits cleanly beside the breakout board with 9 mm clearance) and plug in the panel's white 5V connector.</li>
          <li>Connect your <strong>5V 4A adapter</strong> to verify the display boots cleanly, then unplug before closing.</li>
        </ol>
        <div class="warn-line">Unplug 5V barrel power before ever connecting USB-C to a computer (unless using a 1N5819 diode on VIN).</div>
      </div>
      <label class="done-toggle"><input type="checkbox" data-id="s5" /> Mark step complete</label>
    </div>
  </article>

  <!-- STEP 06 -->
  <article class="step" data-step="6">
    <div class="step-visual">
      <img src="{s[5]}" alt="Step 6: Close Back Covers" />
    </div>
    <div class="step-info">
      <div>
        <div class="step-top">
          <div class="step-num">06</div>
          <div class="parts-pill">Back Covers L &amp; R · 8× M3×10 Flat</div>
        </div>
        <h2>Close the Back Covers</h2>
        <ol>
          <li>Tuck the ribbon cable and power leads neatly into the open center cavity (keep clear of the upper keyhole fences).</li>
          <li>Lower <strong>Back Cover Left</strong> (with mounted breakout board) and <strong>Back Cover Right</strong> onto the frame.</li>
          <li>Fasten with <strong>8× M3×10 flat-head screws</strong> so every screw head sits flush with the back.</li>
        </ol>
      </div>
      <label class="done-toggle"><input type="checkbox" data-id="s6" /> Mark step complete</label>
    </div>
  </article>

  <!-- STEP 07 -->
  <article class="step" data-step="7">
    <div class="step-visual">
      <img src="{s[6]}" alt="Step 7: Slide On Feet or Wall Mount" />
    </div>
    <div class="step-info">
      <div>
        <div class="step-top">
          <div class="step-num">07</div>
          <div class="parts-pill">Foot Left &amp; Foot Right</div>
        </div>
        <h2>Tabletop Stand or Wall Mount</h2>
        <ol>
          <li><strong>Tabletop (7° Tilt):</strong> With the back covers still bolted shut, slide <strong>Foot Left</strong> and <strong>Foot Right</strong> straight into the rear-notched bottom dovetail slots until they click into the detent and stop flush against the back cover.</li>
          <li><strong>Wall Mount:</strong> Pull both feet straight off by hand (no screws to remove!) and hang on two drywall screws spaced <strong>164 mm (6.46")</strong> apart horizontally.</li>
          <li>Plug in 5V power — future firmware updates arrive automatically over WiFi!</li>
        </ol>
      </div>
      <label class="done-toggle"><input type="checkbox" data-id="s7" /> Mark step complete</label>
    </div>
  </article>

  <footer>Sports Scoreboard · 7-Step Assembly Guide (Prototype 2 · Vertical Splice Plates, Support-Free Nut Traps &amp; Tool-Free Slide-In Feet)</footer>
</main>

<script>
  const KEY = "scoreboard_simple_steps_proto2";
  const cbs = Array.from(document.querySelectorAll(".done-toggle input"));
  function sync() {{
    let n = 0;
    const state = {{}};
    cbs.forEach(cb => {{
      const card = cb.closest(".step");
      card.classList.toggle("done", cb.checked);
      if (cb.checked) {{ n++; state[cb.dataset.id] = true; }}
    }});
    document.getElementById("barFill").style.width = `${{(n / cbs.length) * 100}}%`;
    document.getElementById("barText").textContent = `${{n}} / ${{cbs.length}}`;
    try {{ localStorage.setItem(KEY, JSON.stringify(state)); }} catch (e) {{}}
  }}
  try {{
    const saved = JSON.parse(localStorage.getItem(KEY) || "{{}}");
    cbs.forEach(cb => {{ if (saved[cb.dataset.id]) cb.checked = true; }});
  }} catch (e) {{}}
  cbs.forEach(cb => cb.addEventListener("change", sync));
  sync();
</script>
</body>
</html>
"""
    with open(OUT_HTML, "w", encoding="utf-8") as f:
        f.write(html)
    print(f"Built Prototype 2 step-by-step HTML guide: {OUT_HTML} ({os.path.getsize(OUT_HTML) // 1024} KB)")


if __name__ == "__main__":
    render_all_steps()
    build_html()
