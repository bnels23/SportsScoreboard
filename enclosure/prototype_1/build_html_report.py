"""
Build a standalone, print-friendly, interactive HTML Assembly & Wiring Guide
for the Sports Scoreboard enclosure, with embedded high-res 3D renders and inline SVG wiring diagrams.

Output:
  enclosure/SportsScoreboard_Assembly_Guide.html
"""

import os
import base64

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
RENDER_DIR = os.path.join(BASE_DIR, "output", "renders")
OUT_HTML = os.path.join(BASE_DIR, "SportsScoreboard_Assembly_Guide.html")


def img_b64(filename: str) -> str:
    path = os.path.join(RENDER_DIR, filename)
    with open(path, "rb") as f:
        return "data:image/png;base64," + base64.b64encode(f.read()).decode("ascii")


def main():
    img_plates = img_b64("bambu_plates_preview.png")
    img_asm = img_b64("assembled_views.png")
    img_exp = img_b64("exploded_assembly.png")

    html = f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8" />
<meta name="viewport" content="width=device-width, initial-scale=1.0" />
<title>Sports Scoreboard — 3D Print, Wiring &amp; Assembly Guide</title>
<style>
  :root {{
    --bg: #f4f6f9;
    --surface: #ffffff;
    --ink: #1e2430;
    --muted: #5a6578;
    --border: #dce2ec;
    --accent: #2563eb;
    --accent-soft: #eff6ff;
    --green: #15803d;
    --green-soft: #f0fdf4;
    --amber: #b45309;
    --amber-soft: #fffbeb;
    --red: #b91c1c;
    --red-soft: #fef2f2;
    --radius: 12px;
  }}

  * {{ box-sizing: border-box; }}
  body {{
    margin: 0;
    font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Inter, Helvetica, Arial, sans-serif;
    background: var(--bg);
    color: var(--ink);
    line-height: 1.55;
  }}

  header.hero {{
    background: linear-gradient(135deg, #111827 0%, #1e293b 60%, #1e3a5f 100%);
    color: #fff;
    padding: 36px 24px 30px;
    border-bottom: 4px solid #3b82f6;
  }}
  .container {{
    max-width: 1120px;
    margin: 0 auto;
    padding: 0 20px;
  }}
  .hero-top {{
    display: flex;
    flex-wrap: wrap;
    justify-content: space-between;
    align-items: flex-start;
    gap: 16px;
  }}
  .hero h1 {{
    margin: 0 0 6px;
    font-size: 2rem;
    letter-spacing: -0.02em;
  }}
  .hero p.subtitle {{
    margin: 0;
    color: #cbd5e1;
    font-size: 1.02rem;
  }}
  .badge-row {{
    display: flex;
    flex-wrap: wrap;
    gap: 8px;
    margin-top: 16px;
  }}
  .badge {{
    background: rgba(255,255,255,0.12);
    border: 1px solid rgba(255,255,255,0.22);
    color: #f8fafc;
    padding: 4px 11px;
    border-radius: 999px;
    font-size: 0.82rem;
    font-weight: 600;
  }}
  .badge.ok {{
    background: rgba(34, 197, 94, 0.22);
    border-color: rgba(74, 222, 128, 0.5);
    color: #dcfce7;
  }}

  .toolbar {{
    display: flex;
    gap: 10px;
    align-items: center;
  }}
  .btn {{
    appearance: none;
    border: 1px solid rgba(255,255,255,0.28);
    background: rgba(255,255,255,0.12);
    color: #fff;
    padding: 8px 14px;
    border-radius: 8px;
    font-size: 0.86rem;
    font-weight: 600;
    cursor: pointer;
    transition: background 0.15s;
  }}
  .btn:hover {{ background: rgba(255,255,255,0.22); }}

  nav.toc {{
    position: sticky;
    top: 0;
    z-index: 20;
    background: rgba(255,255,255,0.95);
    backdrop-filter: blur(8px);
    border-bottom: 1px solid var(--border);
  }}
  nav.toc .container {{
    display: flex;
    flex-wrap: wrap;
    gap: 4px 18px;
    padding: 10px 20px;
    align-items: center;
    justify-content: space-between;
  }}
  .toc-links {{
    display: flex;
    flex-wrap: wrap;
    gap: 16px;
  }}
  .toc-links a {{
    text-decoration: none;
    color: var(--muted);
    font-size: 0.88rem;
    font-weight: 600;
  }}
  .toc-links a:hover {{ color: var(--accent); }}
  .progress-pill {{
    font-size: 0.82rem;
    font-weight: 700;
    color: var(--accent);
    background: var(--accent-soft);
    padding: 4px 12px;
    border-radius: 999px;
  }}

  main {{ padding: 26px 0 60px; }}
  section.card {{
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: var(--radius);
    padding: 24px 26px;
    margin-bottom: 22px;
    box-shadow: 0 2px 6px rgba(15, 23, 42, 0.04);
  }}
  section.card h2 {{
    margin: 0 0 14px;
    font-size: 1.32rem;
    display: flex;
    align-items: center;
    gap: 10px;
    border-bottom: 2px solid var(--bg);
    padding-bottom: 10px;
  }}
  .sec-num {{
    display: inline-flex;
    align-items: center;
    justify-content: center;
    width: 28px;
    height: 28px;
    border-radius: 8px;
    background: var(--accent);
    color: #fff;
    font-size: 0.88rem;
    font-weight: 700;
    flex-shrink: 0;
  }}

  .kpi-grid {{
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(180px, 1fr));
    gap: 12px;
    margin-bottom: 18px;
  }}
  .kpi {{
    background: var(--bg);
    border: 1px solid var(--border);
    border-radius: 10px;
    padding: 12px 14px;
  }}
  .kpi .label {{ font-size: 0.76rem; text-transform: uppercase; letter-spacing: 0.05em; color: var(--muted); font-weight: 700; }}
  .kpi .val {{ font-size: 1.15rem; font-weight: 800; color: var(--ink); margin-top: 2px; }}
  .kpi .sub {{ font-size: 0.8rem; color: var(--muted); }}

  .callout {{
    padding: 13px 16px;
    border-radius: 10px;
    border-left: 4px solid;
    margin: 14px 0;
    font-size: 0.93rem;
  }}
  .callout.warn {{ background: var(--red-soft); border-color: var(--red); color: #7f1d1d; }}
  .callout.tip  {{ background: var(--green-soft); border-color: var(--green); color: #14532d; }}
  .callout.info {{ background: var(--accent-soft); border-color: var(--accent); color: #1e3a8a; }}
  .callout.note {{ background: var(--amber-soft); border-color: var(--amber); color: #78350f; }}

  table {{
    width: 100%;
    border-collapse: collapse;
    margin: 12px 0;
    font-size: 0.91rem;
  }}
  th, td {{
    text-align: left;
    padding: 9px 11px;
    border-bottom: 1px solid var(--border);
    vertical-align: top;
  }}
  th {{
    background: #f8fafc;
    font-weight: 700;
    font-size: 0.82rem;
    text-transform: uppercase;
    letter-spacing: 0.04em;
    color: var(--muted);
  }}
  tr:last-child td {{ border-bottom: none; }}
  code {{
    background: #eef2f7;
    padding: 2px 6px;
    border-radius: 5px;
    font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace;
    font-size: 0.86em;
    color: #0f172a;
  }}

  figure {{
    margin: 16px 0;
    background: #f8fafc;
    border: 1px solid var(--border);
    border-radius: 10px;
    padding: 12px;
    text-align: center;
  }}
  figure img {{
    max-width: 100%;
    height: auto;
    border-radius: 6px;
    display: block;
    margin: 0 auto;
  }}
  figcaption {{
    margin-top: 8px;
    font-size: 0.85rem;
    color: var(--muted);
  }}

  .two-col {{
    display: grid;
    grid-template-columns: 1fr 1fr;
    gap: 18px;
  }}
  @media (max-width: 820px) {{
    .two-col {{ grid-template-columns: 1fr; }}
  }}

  .check-row {{
    display: flex;
    align-items: flex-start;
    gap: 10px;
    padding: 8px 10px;
    border-radius: 8px;
    transition: background 0.12s;
    cursor: pointer;
  }}
  .check-row:hover {{ background: #f8fafc; }}
  .check-row input[type="checkbox"] {{
    margin-top: 4px;
    width: 17px;
    height: 17px;
    accent-color: var(--accent);
    flex-shrink: 0;
    cursor: pointer;
  }}
  .check-row.done {{
    opacity: 0.62;
  }}
  .check-row.done .check-title {{
    text-decoration: line-through;
  }}

  .step-card {{
    border: 1px solid var(--border);
    border-radius: 10px;
    padding: 14px 16px;
    margin-bottom: 12px;
    background: #fff;
  }}
  .step-card.done {{
    background: #f8fafc;
    border-color: #cbd5e1;
  }}
  .step-head {{
    display: flex;
    align-items: center;
    gap: 10px;
    font-weight: 700;
    font-size: 1.02rem;
    cursor: pointer;
  }}
  .step-head input {{
    width: 19px;
    height: 19px;
    accent-color: var(--green);
    cursor: pointer;
  }}
  .step-tag {{
    margin-left: auto;
    font-size: 0.76rem;
    font-weight: 700;
    padding: 3px 9px;
    border-radius: 999px;
    background: var(--bg);
    color: var(--muted);
  }}
  .step-body {{
    margin: 8px 0 0 29px;
    font-size: 0.93rem;
    color: #334155;
  }}
  .step-body ul {{
    margin: 6px 0 0;
    padding-left: 18px;
  }}
  .step-body li {{ margin-bottom: 4px; }}

  .pin-chip {{
    display: inline-block;
    padding: 2px 8px;
    border-radius: 5px;
    font-weight: 700;
    font-family: ui-monospace, Consolas, monospace;
    font-size: 0.84rem;
    min-width: 44px;
    text-align: center;
  }}
  .c-red    {{ background: #fee2e2; color: #991b1b; }}
  .c-green  {{ background: #dcfce7; color: #166534; }}
  .c-blue   {{ background: #dbeafe; color: #1e40af; }}
  .c-amber  {{ background: #fef3c7; color: #92400e; }}
  .c-purple {{ background: #f3e8ff; color: #6b21a8; }}
  .c-gray   {{ background: #e2e8f0; color: #334155; }}

  .svg-wrap {{
    background: #ffffff;
    border: 1px solid var(--border);
    border-radius: 10px;
    padding: 14px;
    overflow-x: auto;
  }}

  footer {{
    text-align: center;
    color: var(--muted);
    font-size: 0.84rem;
    margin-top: 24px;
  }}

  @media print {{
    nav.toc, .toolbar {{ display: none !important; }}
    body {{ background: #fff; }}
    section.card {{ box-shadow: none; break-inside: avoid; page-break-inside: avoid; }}
    header.hero {{ -webkit-print-color-adjust: exact; print-color-adjust: exact; }}
  }}
</style>
</head>
<body>

<header class="hero">
  <div class="container">
    <div class="hero-top">
      <div>
        <h1>Sports Scoreboard — Assembly &amp; Wiring Guide</h1>
        <p class="subtitle">Waveshare P4 64×32 RGB Matrix · 30-Pin ESP32-WROOM-32 (USB-C) · Bambu Lab P1S Enclosure (Rev 2 Audited)</p>
        <div class="badge-row">
          <span class="badge ok">✓ 0.0 mm³ Collision Audit Passed</span>
          <span class="badge">Bambu P1S · PLA · 4 Beds</span>
          <span class="badge">~8h 10m · ~305g Filament</span>
          <span class="badge">Tabletop (7° Tilt) + Wall Mount</span>
        </div>
      </div>
      <div class="toolbar">
        <button class="btn" onclick="window.print()">🖨️ Print Guide</button>
        <button class="btn" onclick="resetChecks()">↺ Reset Checklist</button>
      </div>
    </div>
  </div>
</header>

<nav class="toc">
  <div class="container">
    <div class="toc-links">
      <a href="#overview">1. Overview &amp; Renders</a>
      <a href="#printing">2. Bambu P1S Beds</a>
      <a href="#hardware">3. Hardware List</a>
      <a href="#wiring">4. Power &amp; HUB75 Wiring</a>
      <a href="#assembly">5. Step-by-Step Assembly</a>
      <a href="#setup">6. First Boot &amp; Reset</a>
    </div>
    <div class="progress-pill" id="progressPill">Progress: 0%</div>
  </div>
</nav>

<main class="container">

  <!-- SECTION 1: OVERVIEW & VISUAL RENDERS -->
  <section class="card" id="overview">
    <h2><span class="sec-num">1</span> Overview &amp; 3D Renders</h2>
    <div class="kpi-grid">
      <div class="kpi">
        <div class="label">Outer Dimensions</div>
        <div class="val">264.6 × 136.6 × 44.6 mm</div>
        <div class="sub">10.42" × 5.38" × 1.76"</div>
      </div>
      <div class="kpi">
        <div class="label">LED Matrix Panel</div>
        <div class="val">Waveshare P4 64×32</div>
        <div class="sub">256 × 128 × 14 mm · Perimeter Sandwich</div>
      </div>
      <div class="kpi">
        <div class="label">Power Entry</div>
        <div class="val">Lower-Right Side Wall</div>
        <div class="sub">5.5×2.1 mm Green Screw Terminal</div>
      </div>
      <div class="kpi">
        <div class="label">ESP32 Mount</div>
        <div class="val">15° Tilted Rear Cradle</div>
        <div class="sub">Direct USB-C Access + BOOT Pinhole</div>
      </div>
    </div>

    <figure>
      <img src="{img_asm}" alt="Assembled Sports Scoreboard Enclosure Views" />
      <figcaption><strong>Assembled Views:</strong> Front 3/4 with 7° tabletop tilt, Rear 3/4 showing the angled USB-C bay, BOOT pinhole, convection vents, and wall-mount keyholes, and Right Side showing the recessed barrel jack.</figcaption>
    </figure>

    <figure>
      <img src="{img_exp}" alt="Exploded Assembly View" />
      <figcaption><strong>Exploded Assembly:</strong> How the Left/Right Front Frame, Alignment Pins, LED Panel, Barrel Jack + Clamp, 30-Pin ESP32 + 15° Cradle, Left/Right Back Covers, and Slide-In Tabletop Feet fit together.</figcaption>
    </figure>
  </section>

  <!-- SECTION 2: BAMBU LAB P1S PRINT PLAN -->
  <section class="card" id="printing">
    <h2><span class="sec-num">2</span> 3D Printing Plan — Bambu Lab P1S (PLA)</h2>
    <p>Open <code>enclosure/output/SportsScoreboard_BambuP1S.3mf</code> in Bambu Studio. All 4 beds are pre-oriented, pre-sliced, and configured for the <strong>Bambu Lab P1S (0.4 mm nozzle)</strong>. Simply pick a bed and click <strong>Print Plate</strong>.</p>

    <div class="callout info">
      <strong>Global Settings Baked Into the .3mf:</strong> <code>0.20 mm</code> layers · <code>3</code> walls · <code>5</code> top / <code>4</code> bottom shells · <code>15% Gyroid</code> infill · <code>0.15 mm</code> elephant-foot compensation · aligned seams · <strong>Bambu PLA Basic</strong> (swap to Generic PLA in 1 click if needed).
    </div>

    <table>
      <thead>
        <tr>
          <th style="width:40px">Done</th>
          <th>Bed Name</th>
          <th>Parts Included</th>
          <th>Est. Time</th>
          <th>PLA</th>
          <th>Per-Object Settings Baked In</th>
        </tr>
      </thead>
      <tbody>
        <tr>
          <td><input type="checkbox" class="track" data-id="bed1" /></td>
          <td><strong>Bed 1</strong><br/>Frame Left &amp; Hardware</td>
          <td><code>Frame_Left</code>, <code>Foot_Left</code>, <code>Foot_Right</code>, <code>ESP32_Cradle</code>, <code>Barrel_Clamp</code>, <code>Alignment_Pin_1</code>, <code>Alignment_Pin_2</code></td>
          <td>2h 57m</td>
          <td>103 g</td>
          <td><strong>Tree (Auto, build plate only)</strong> on <code>Frame_Left</code> only; 4 walls / 25% gyroid on feet &amp; clamp; 100% infill horizontal pins (zero brim).</td>
        </tr>
        <tr>
          <td><input type="checkbox" class="track" data-id="bed2" /></td>
          <td><strong>Bed 2</strong><br/>Frame Right</td>
          <td><code>Frame_Right</code></td>
          <td>2h 27m</td>
          <td>82 g</td>
          <td><strong>Tree (Auto, build plate only)</strong> for internal rear M3 bosses &amp; barrel jack cradle. Front bezel prints flat on PEI.</td>
        </tr>
        <tr>
          <td><input type="checkbox" class="track" data-id="bed3" /></td>
          <td><strong>Bed 3</strong><br/>Back Cover Left</td>
          <td><code>BackCover_Left</code></td>
          <td>1h 23m</td>
          <td>60 g</td>
          <td><strong>Zero supports</strong> (0.1 mm² overhang). Outer face flat on PEI plate.</td>
        </tr>
        <tr>
          <td><input type="checkbox" class="track" data-id="bed4" /></td>
          <td><strong>Bed 4</strong><br/>Back Cover Right</td>
          <td><code>BackCover_Right</code></td>
          <td>1h 23m</td>
          <td>61 g</td>
          <td><strong>Zero supports</strong> (0.0 mm² overhang). Outer face flat on PEI plate.</td>
        </tr>
      </tbody>
    </table>

    <figure>
      <img src="{img_plates}" alt="Bambu Studio 4 Print Beds Preview" />
      <figcaption><strong>Verified Bambu Studio Bed Layout:</strong> All 4 beds sliced cleanly with zero warnings (~8h 10m / ~305 g PLA total).</figcaption>
    </figure>
  </section>

  <!-- SECTION 3: HARDWARE & TOOLS CHECKLIST -->
  <section class="card" id="hardware">
    <h2><span class="sec-num">3</span> Hardware &amp; Tools Checklist</h2>
    <p>Every M3 nut drops into a printed captive hex trap — <strong>no brass heat-set inserts required</strong>. One standard ~$8 M3 flat-head + socket-head screw &amp; nut assortment kit covers the entire build.</p>

    <div class="two-col">
      <div>
        <h3>Fasteners &amp; Electronics</h3>
        <label class="check-row"><input type="checkbox" class="track" data-id="hw1" /><div><span class="check-title"><strong>10× M3 × 10 mm flat-head (countersunk) screws</strong></span><br/><small>8× for Back Covers (sit flush for wall mount) + 2× for <code>ESP32_Cradle</code></small></div></label>
        <label class="check-row"><input type="checkbox" class="track" data-id="hw2" /><div><span class="check-title"><strong>2× M3 × 12 mm screws</strong> (socket or pan head)</span><br/><small>Bolts <code>Frame_Left</code> and <code>Frame_Right</code> together across center seam</small></div></label>
        <label class="check-row"><input type="checkbox" class="track" data-id="hw3" /><div><span class="check-title"><strong>2× M3 × 10 mm screws</strong> (socket or pan head)</span><br/><small>Bolts <code>Barrel_Clamp</code> over the green barrel jack adapter</small></div></label>
        <label class="check-row"><input type="checkbox" class="track" data-id="hw4" /><div><span class="check-title"><strong>14× M3 hex nuts</strong> (standard 5.5 mm across-flats)</span><br/><small>8× frame perimeter, 2× center seam, 2× barrel clamp, 2× ESP32 cradle</small></div></label>
        <label class="check-row"><input type="checkbox" class="track" data-id="hw5" /><div><span class="check-title"><strong>5V 4A DC Power Supply</strong> (5.5×2.1 mm center-positive)</span><br/><small>Plus your green screw-terminal barrel jack adapter &amp; panel VH4 power harness</small></div></label>
        <label class="check-row"><input type="checkbox" class="track" data-id="hw6" /><div><span class="check-title"><em>Optional:</em> <strong>1N5819 Schottky Diode</strong> + <strong>1000 µF 10V/16V Cap</strong></span><br/><small>Diode blocks USB backfeed; capacitor prevents bright-white brownouts</small></div></label>
      </div>
      <div>
        <h3>Workbench Tools</h3>
        <label class="check-row"><input type="checkbox" class="track" data-id="tl1" /><div><span class="check-title"><strong>Soldering iron, rosin-core solder &amp; 2–3 mm heat-shrink</strong></span><br/><small>For soldering HUB75 ribbon wires &amp; 5V/GND leads to ESP32 pins</small></div></label>
        <label class="check-row"><input type="checkbox" class="track" data-id="tl2" /><div><span class="check-title"><strong>2.0 mm hex key</strong> (or Phillips screwdriver for your M3 heads)</span><br/><small>Plus small flathead screwdriver for the green terminal screws</small></div></label>
        <label class="check-row"><input type="checkbox" class="track" data-id="tl3" /><div><span class="check-title"><strong>Flush cutters &amp; needle-nose pliers</strong></span><br/><small>To pop off Tree supports cleanly from <code>Frame_Left</code> &amp; <code>Frame_Right</code></small></div></label>
        <label class="check-row"><input type="checkbox" class="track" data-id="tl4" /><div><span class="check-title"><strong>22 AWG red/black stranded wire</strong> (~15 cm each)</span><br/><small>Runs 5V &amp; GND from green screw terminal to ESP32 <code>VIN</code> &amp; <code>GND</code></small></div></label>
        <label class="check-row"><input type="checkbox" class="track" data-id="tl5" /><div><span class="check-title"><strong>Soft towel or foam mat</strong></span><br/><small>Protects the bare SMD LEDs while assembling face-down</small></div></label>
      </div>
    </div>
  </section>

  <!-- SECTION 4: WIRING DIAGRAM & PINOUT -->
  <section class="card" id="wiring">
    <h2><span class="sec-num">4</span> Power Distribution &amp; HUB75 Solder Map</h2>

    <div class="callout warn">
      <strong>⚠️ Important Power Safety Rule:</strong> Never power the LED panel through the ESP32 USB port. And unless you install the optional <strong>1N5819 Schottky diode</strong> in series on the <code>5V → ESP32 VIN</code> wire, <strong>always unplug the 5V barrel jack</strong> before plugging a computer into the rear USB-C port!
    </div>

    <div class="svg-wrap">
      <svg viewBox="0 0 980 285" width="100%" xmlns="http://www.w3.org/2000/svg" style="font-family: -apple-system, Segoe UI, sans-serif;">
        <!-- Background -->
        <rect x="0" y="0" width="980" height="285" rx="10" fill="#f8fafc"/>
        <text x="20" y="28" font-size="15" font-weight="700" fill="#0f172a">5V 4A Power Distribution Schematic (Inside Lower-Right Cavity)</text>

        <!-- Wall Adapter -->
        <rect x="20" y="95" width="145" height="90" rx="10" fill="#1e293b" stroke="#0f172a" stroke-width="2"/>
        <text x="92" y="130" text-anchor="middle" font-size="13" font-weight="700" fill="#ffffff">5V 4A Adapter</text>
        <text x="92" y="150" text-anchor="middle" font-size="11" fill="#94a3b8">5.5 × 2.1 mm</text>
        <text x="92" y="166" text-anchor="middle" font-size="11" fill="#94a3b8">Center Positive</text>

        <!-- Arrow to Barrel Jack -->
        <line x1="165" y1="140" x2="225" y2="140" stroke="#475569" stroke-width="4"/>
        <polygon points="225,133 238,140 225,147" fill="#475569"/>

        <!-- Green Screw Terminal Barrel Jack -->
        <rect x="240" y="88" width="175" height="104" rx="10" fill="#1e293b" stroke="#0f172a" stroke-width="2"/>
        <rect x="355" y="96" width="52" height="88" rx="6" fill="#16a34a" stroke="#14532d" stroke-width="2"/>
        <text x="296" y="128" text-anchor="middle" font-size="12" font-weight="700" fill="#ffffff">Barrel Jack</text>
        <text x="296" y="146" text-anchor="middle" font-size="11" fill="#cbd5e1">Clamped in</text>
        <text x="296" y="161" text-anchor="middle" font-size="11" fill="#cbd5e1">Right Cradle</text>
        <circle cx="381" cy="118" r="11" fill="#dcfce7" stroke="#14532d" stroke-width="1.5"/>
        <text x="381" y="123" text-anchor="middle" font-size="15" font-weight="800" fill="#14532d">+</text>
        <circle cx="381" cy="162" r="11" fill="#dcfce7" stroke="#14532d" stroke-width="1.5"/>
        <text x="381" y="167" text-anchor="middle" font-size="16" font-weight="800" fill="#14532d">−</text>

        <!-- Optional 1000uF Cap across + and - -->
        <line x1="455" y1="118" x2="455" y2="162" stroke="#64748b" stroke-width="2" stroke-dasharray="4 3"/>
        <rect x="432" y="129" width="46" height="22" rx="4" fill="#e0f2fe" stroke="#0284c7" stroke-width="1.5"/>
        <text x="455" y="144" text-anchor="middle" font-size="10" font-weight="700" fill="#0369a1">1000µF</text>
        <text x="455" y="182" text-anchor="middle" font-size="9.5" fill="#64748b">(optional)</text>

        <!-- +5V Red Bus -->
        <path d="M 407 118 L 500 118 L 500 78 L 745 78" fill="none" stroke="#dc2626" stroke-width="4"/>
        <path d="M 500 118 L 500 205 L 555 205" fill="none" stroke="#dc2626" stroke-width="3"/>
        <circle cx="500" cy="118" r="5" fill="#dc2626"/>
        <text x="620" y="70" text-anchor="middle" font-size="11" font-weight="700" fill="#b91c1c">Heavy 18–20 AWG Red (Panel Harness)</text>

        <!-- Optional 1N5819 Diode on ESP32 VIN -->
        <rect x="555" y="191" width="115" height="28" rx="6" fill="#fef3c7" stroke="#d97706" stroke-width="1.5"/>
        <text x="612" y="209" text-anchor="middle" font-size="11" font-weight="700" fill="#92400e">1N5819 ►| (opt.)</text>
        <line x1="670" y1="205" x2="745" y2="205" stroke="#dc2626" stroke-width="3"/>
        <text x="612" y="185" text-anchor="middle" font-size="10" fill="#92400e">22 AWG Red (Stripe → ESP32)</text>

        <!-- GND Black Bus -->
        <path d="M 407 162 L 520 162 L 520 112 L 745 112" fill="none" stroke="#1e293b" stroke-width="4"/>
        <path d="M 520 162 L 520 242 L 745 242" fill="none" stroke="#1e293b" stroke-width="3"/>
        <circle cx="520" cy="162" r="5" fill="#1e293b"/>
        <text x="625" y="105" text-anchor="middle" font-size="11" font-weight="700" fill="#1e293b">Heavy 18–20 AWG Black (Panel Harness)</text>
        <text x="625" y="258" text-anchor="middle" font-size="10.5" font-weight="600" fill="#334155">22 AWG Black (Common Ground)</text>

        <!-- Waveshare Panel Power Block -->
        <rect x="745" y="52" width="215" height="84" rx="10" fill="#0f172a" stroke="#334155" stroke-width="2"/>
        <text x="852" y="80" text-anchor="middle" font-size="13" font-weight="700" fill="#ffffff">Waveshare P4 64×32</text>
        <text x="852" y="99" text-anchor="middle" font-size="11" fill="#f87171">VH4 Red → +5V (VCC)</text>
        <text x="852" y="117" text-anchor="middle" font-size="11" fill="#cbd5e1">VH4 Black → GND</text>

        <!-- ESP32 Power Block -->
        <rect x="745" y="176" width="215" height="86" rx="10" fill="#1d4ed8" stroke="#1e3a8a" stroke-width="2"/>
        <text x="852" y="203" text-anchor="middle" font-size="13" font-weight="700" fill="#ffffff">30-Pin ESP32-WROOM-32</text>
        <text x="852" y="222" text-anchor="middle" font-size="11" fill="#fecaca">Red → VIN (5V pin)</text>
        <text x="852" y="240" text-anchor="middle" font-size="11" fill="#dbeafe">Black → GND pin</text>
      </svg>
    </div>

    <div class="callout tip">
      <strong>💡 Soldering Pro Tip:</strong> Keep the 16-pin HUB75 plug attached on the panel side! Cut the <em>far</em> end off the included HUB75 ribbon cable (~14–16 cm long), peel apart each strand, strip 4 mm, slide on heat-shrink tubing, and solder directly to the ESP32 header pins below. That lets you unplug the panel from the ESP32 in 1 second if you ever troubleshoot.
    </div>

    <h3>HUB75 Data Pinout (Check Off Each Solder Joint)</h3>
    <p>Verified against <code>include/Config.h</code>. Standard HUB75 2×8 IDC header (notch on left, Pin 1 = top-left red stripe on ribbon cable):</p>

    <div class="two-col">
      <table>
        <thead>
          <tr><th style="width:36px">✓</th><th>HUB75 Pin</th><th>Signal</th><th>ESP32 GPIO</th></tr>
        </thead>
        <tbody>
          <tr><td><input type="checkbox" class="track" data-id="p_r1"/></td><td>Pin 1 (Odd)</td><td><span class="pin-chip c-red">R1</span></td><td><strong>GPIO 25</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_g1"/></td><td>Pin 2 (Even)</td><td><span class="pin-chip c-green">G1</span></td><td><strong>GPIO 26</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_b1"/></td><td>Pin 3 (Odd)</td><td><span class="pin-chip c-blue">B1</span></td><td><strong>GPIO 27</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_gnd1"/></td><td>Pin 4 (Even)</td><td><span class="pin-chip c-gray">GND</span></td><td><strong>GND</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_r2"/></td><td>Pin 5 (Odd)</td><td><span class="pin-chip c-red">R2</span></td><td><strong>GPIO 14</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_g2"/></td><td>Pin 6 (Even)</td><td><span class="pin-chip c-green">G2</span></td><td><strong>GPIO 13</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_b2"/></td><td>Pin 7 (Odd)</td><td><span class="pin-chip c-blue">B2</span></td><td><strong>GPIO 33</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_e"/></td><td>Pin 8 (Even)</td><td><span class="pin-chip c-gray">E / GND</span></td><td><em>Not connected</em> (1/16 scan)</td></tr>
        </tbody>
      </table>

      <table>
        <thead>
          <tr><th style="width:36px">✓</th><th>HUB75 Pin</th><th>Signal</th><th>ESP32 GPIO</th></tr>
        </thead>
        <tbody>
          <tr><td><input type="checkbox" class="track" data-id="p_a"/></td><td>Pin 9 (Odd)</td><td><span class="pin-chip c-amber">A</span></td><td><strong>GPIO 23</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_b"/></td><td>Pin 10 (Even)</td><td><span class="pin-chip c-amber">B</span></td><td><strong>GPIO 22</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_c"/></td><td>Pin 11 (Odd)</td><td><span class="pin-chip c-amber">C</span></td><td><strong>GPIO 21</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_d"/></td><td>Pin 12 (Even)</td><td><span class="pin-chip c-amber">D</span></td><td><strong>GPIO 19</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_clk"/></td><td>Pin 13 (Odd)</td><td><span class="pin-chip c-purple">CLK</span></td><td><strong>GPIO 18</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_lat"/></td><td>Pin 14 (Even)</td><td><span class="pin-chip c-purple">LAT</span></td><td><strong>GPIO 4</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_oe"/></td><td>Pin 15 (Odd)</td><td><span class="pin-chip c-purple">OE</span></td><td><strong>GPIO 32</strong></td></tr>
          <tr><td><input type="checkbox" class="track" data-id="p_gnd2"/></td><td>Pin 16 (Even)</td><td><span class="pin-chip c-gray">GND</span></td><td><strong>GND</strong> (tie with Pin 4)</td></tr>
        </tbody>
      </table>
    </div>
    <p style="font-size:0.88rem;color:var(--muted);margin-top:4px;"><strong>Note:</strong> Always double-check the silkscreen printed right next to the <code>HUB75 IN</code> port on the back of your Waveshare panel (some panels label <code>R0/G0/B0/R1/G1/B1</code> instead of <code>R1/G1/B1/R2/G2/B2</code> and <code>STB</code> instead of <code>LAT</code>). <code>GPIO 0 (BOOT)</code> is intentionally left unwired for the 5-second WiFi reset.</p>
  </section>

  <!-- SECTION 5: STEP-BY-STEP ASSEMBLY -->
  <section class="card" id="assembly">
    <h2><span class="sec-num">5</span> Step-by-Step Workbench Assembly</h2>

    <div class="step-card" id="card-s1">
      <label class="step-head">
        <input type="checkbox" class="track step-cb" data-id="step1" data-card="card-s1" />
        <span>Step 1 — Clean Tree Supports &amp; Pre-Load Captive M3 Nuts</span>
        <span class="step-tag">12× M3 Hex Nuts</span>
      </label>
      <div class="step-body">
        <ul>
          <li>Pop the Tree supports cleanly out of the inside rear cavities of <code>Frame_Left</code> and <code>Frame_Right</code> using needle-nose pliers.</li>
          <li>Slide <strong>8× M3 hex nuts</strong> into the side slots of the 8 perimeter BackCover bosses (4 on Left, 4 on Right).</li>
          <li>Slide <strong>2× M3 hex nuts</strong> into the inward-facing side slots of the two barrel-jack clamp lugs on <code>Frame_Right</code>.</li>
          <li>Drop <strong>2× M3 hex nuts</strong> into the hex pockets on the center-seam joining flanges of <code>Frame_Right</code>.</li>
        </ul>
      </div>
    </div>

    <div class="step-card" id="card-s2">
      <label class="step-head">
        <input type="checkbox" class="track step-cb" data-id="step2" data-card="card-s2" />
        <span>Step 2 — Join Front Frame Halves</span>
        <span class="step-tag">2× Pins · 2× M3×12</span>
      </label>
      <div class="step-body">
        <ul>
          <li>Press <code>Alignment_Pin_1</code> and <code>Alignment_Pin_2</code> halfway into the two center-seam dowel holes of <code>Frame_Left</code>.</li>
          <li>Slide <code>Frame_Right</code> onto the pins until the front bezel seam closes dead flush.</li>
          <li>Insert <strong>2× M3 × 12 mm screws</strong> horizontally through the top and bottom center flanges (from left to right) and tighten snugly into the captive M3 nuts.</li>
        </ul>
      </div>
    </div>

    <div class="step-card" id="card-s3">
      <label class="step-head">
        <input type="checkbox" class="track step-cb" data-id="step3" data-card="card-s3" />
        <span>Step 3 — Seat the Waveshare P4 64×32 LED Panel</span>
        <span class="step-tag">Perimeter Sandwich</span>
      </label>
      <div class="step-body">
        <ul>
          <li>Place the joined frame <strong>face-down on a soft towel</strong>.</li>
          <li>Check the orientation arrows on the back of the panel so the top of the display matches the top of the frame (barrel jack cradle should be on your <strong>lower-left</strong> when looking at the back, which is <strong>lower-right</strong> from the front).</li>
          <li>Drop the panel gently into the bezel recess until it sits flat against the 1.0 mm front lip.</li>
        </ul>
      </div>
    </div>

    <div class="step-card" id="card-s4">
      <label class="step-head">
        <input type="checkbox" class="track step-cb" data-id="step4" data-card="card-s4" />
        <span>Step 4 — Wire &amp; Clamp the Green Barrel Jack</span>
        <span class="step-tag">2× M3×10 · Barrel_Clamp</span>
      </label>
      <div class="step-body">
        <ul>
          <li>Strip and twist together the heavy red panel wire + 22 AWG red ESP32 wire (or add the optional 1N5819 diode on the ESP32 lead) and clamp firmly under the <code>+</code> green terminal screw. Repeat for both black ground wires under <code>−</code>.</li>
          <li><em>Optional:</em> Add a 1000 µF 10V/16V capacitor across <code>+</code> and <code>−</code> (white negative stripe on <code>−</code>).</li>
          <li>Drop the barrel jack adapter into the lower-right cradle so the cylindrical barrel nose seats cleanly in the circular side-wall collar and the green terminal block butts firmly against the solid rear backstop (routing wires through the top notch).</li>
          <li>Place <code>Barrel_Clamp</code> across the ribbed neck and tighten with <strong>2× M3 × 10 mm screws</strong>. Test by plugging/unplugging your 5V barrel plug — it should feel rock-solid with zero flex.</li>
        </ul>
      </div>
    </div>

    <div class="step-card" id="card-s5">
      <label class="step-head">
        <input type="checkbox" class="track step-cb" data-id="step5" data-card="card-s5" />
        <span>Step 5 — Mount the 30-Pin ESP32 in the 15° Cradle</span>
        <span class="step-tag">2× M3×10 Flat-Head + 2× Nuts</span>
      </label>
      <div class="step-body">
        <ul>
          <li>Drop <strong>2× M3 hex nuts</strong> into the hex pockets on <code>ESP32_Cradle</code> and bolt the cradle onto the inside face of <code>BackCover_Left</code> using <strong>2× M3 × 10 mm flat-head screws</strong> (the lower end of the 15° ramp points toward the <code>18 × 22 mm</code> USB-C rear cutout).</li>
          <li>Seat your wired 30-pin ESP32-WROOM-32 onto the angled side ledges with the <strong>USB-C port aimed straight into the rear cutout</strong> and the soldered pins/wires pointing into the open electronics cavity. (A tiny dab of hot glue or strip of Kapton/electrical tape across the back rails keeps it rattle-free if desired.)</li>
          <li>Test-fit a straight USB-C cable from the outside of <code>BackCover_Left</code> to verify smooth insertion, then unplug USB.</li>
        </ul>
      </div>
    </div>

    <div class="step-card" id="card-s6">
      <label class="step-head">
        <input type="checkbox" class="track step-cb" data-id="step6" data-card="card-s6" />
        <span>Step 6 — Connect Harness &amp; Bench Smoke Test (Before Closing!)</span>
        <span class="step-tag">5V 4A Test</span>
      </label>
      <div class="step-body">
        <ul>
          <li>Plug the 16-pin HUB75 ribbon cable into the panel's <strong><code>IN</code></strong> header (not <code>OUT</code>!) and plug the heavy red/black VH4 power connector into the panel's 5V socket.</li>
          <li>Double-check polarity (<code>+</code> red to <code>VCC/VIN</code>, <code>−</code> black to <code>GND</code>) one final time.</li>
          <li>Plug in the 5V 4A power supply and confirm the LED panel boots cleanly, displays live scores (or <code>SETUP WIFI</code>), and has no garbled rows. Unplug power before closing.</li>
        </ul>
      </div>
    </div>

    <div class="step-card" id="card-s7">
      <label class="step-head">
        <input type="checkbox" class="track step-cb" data-id="step7" data-card="card-s7" />
        <span>Step 7 — Close Back Covers (Clamping the Panel)</span>
        <span class="step-tag">8× M3×10 Flat-Head</span>
      </label>
      <div class="step-body">
        <ul>
          <li>Tuck the HUB75 ribbon cable and power wires neatly into the open center cavity (keeping wires out of the two upper keyhole fences and clear of the 6 perimeter clamping ribs).</li>
          <li>Lay <code>BackCover_Left</code> and <code>BackCover_Right</code> onto the rear of the frame — the 6 internal clamping ribs gently sandwich the panel's outer back rim against the front bezel.</li>
          <li>Secure with <strong>8× M3 × 10 mm flat-head screws</strong>. All screw heads sit flush below the rear surface.</li>
        </ul>
      </div>
    </div>

    <div class="step-card" id="card-s8">
      <label class="step-head">
        <input type="checkbox" class="track step-cb" data-id="step8" data-card="card-s8" />
        <span>Step 8 — Choose Tabletop Stand or Wall Mount</span>
        <span class="step-tag">Dual Mode</span>
      </label>
      <div class="step-body">
        <ul>
          <li><strong>Tabletop Mode (7° Tilt):</strong> Slide <code>Foot_Left</code> and <code>Foot_Right</code> into the two bottom dovetail slots from the rear until their integrated rear stop tabs hook flush against the back cover.</li>
          <li><strong>Wall-Mount Mode:</strong> Slide both feet off. Drive two #6/#8 drywall screws (head diameter ≤ 8.5 mm) into the wall spaced exactly <strong>164 mm (6.46") apart</strong> horizontally, leaving ~4 mm protruding, and drop the rear keyholes cleanly onto them.</li>
        </ul>
      </div>
    </div>
  </section>

  <!-- SECTION 6: FIRST BOOT & QUICK REFERENCE -->
  <section class="card" id="setup">
    <h2><span class="sec-num">6</span> First Boot, WiFi Setup &amp; Quick Reference</h2>
    <div class="two-col">
      <div>
        <h3>WiFi &amp; Web Dashboard</h3>
        <ul>
          <li><strong>First Boot:</strong> Display shows <code>SETUP WIFI</code> + an 8-character password. Join the <code>Scoreboard-Setup</code> WiFi network on your phone and browse to <code>http://192.168.4.1</code>.</li>
          <li><strong>Live Dashboard:</strong> Once connected, open <code>http://scoreboard.local</code> (or the IP flashed on boot) from any phone/PC on the same WiFi to customize teams, leagues, and brightness.</li>
          <li><strong>Changing WiFi Later:</strong> Insert a paperclip into the rear <strong>BOOT pinhole</strong> (just above/right of the USB-C cutout) and hold for <strong>5 seconds</strong> to clear WiFi and re-enter setup mode.</li>
        </ul>
      </div>
      <div>
        <h3>Firmware &amp; Troubleshooting</h3>
        <ul>
          <li><strong>Flashing Real Panel Firmware:</strong> Unplug 5V barrel jack, connect USB-C, and run <code>python -m platformio run -e esp32_hub75 -t upload</code>.</li>
          <li><strong>Dim or Garbled Rows?</strong> Switch <code>FM6124</code> to <code>FM6126A</code> in <code>include/FrameBuffer.h</code> and re-upload.</li>
          <li><strong>Remote Updates:</strong> Scoreboards automatically check GitHub Releases + <code>remote/config.json</code> on boot and every 6 hours (never rebooting during a live favorite or primetime game).</li>
        </ul>
      </div>
    </div>
  </section>

  <footer>
    Sports Scoreboard Enclosure Rev 2 · Parametric Source: <code>enclosure/generate_enclosure.py</code> · Bambu Studio Project: <code>enclosure/output/SportsScoreboard_BambuP1S.3mf</code>
  </footer>
</main>

<script>
  const STORE_KEY = "scoreboard_assembly_guide_v2";
  const boxes = Array.from(document.querySelectorAll("input.track"));

  function loadState() {{
    try {{
      const saved = JSON.parse(localStorage.getItem(STORE_KEY) || "{{}}");
      boxes.forEach(cb => {{
        if (saved[cb.dataset.id]) cb.checked = true;
      }});
    }} catch (e) {{}}
    syncUI();
  }}

  function saveState() {{
    const data = {{}};
    boxes.forEach(cb => {{ if (cb.checked) data[cb.dataset.id] = true; }});
    try {{ localStorage.setItem(STORE_KEY, JSON.stringify(data)); }} catch (e) {{}}
  }}

  function syncUI() {{
    let done = 0;
    boxes.forEach(cb => {{
      if (cb.checked) done++;
      const row = cb.closest(".check-row");
      if (row) row.classList.toggle("done", cb.checked);
      if (cb.dataset.card) {{
        const card = document.getElementById(cb.dataset.card);
        if (card) card.classList.toggle("done", cb.checked);
      }}
    }});
    const pct = Math.round((done / boxes.length) * 100);
    document.getElementById("progressPill").textContent = `Progress: ${{done}}/${{boxes.length}} (${{pct}}%)`;
  }}

  function resetChecks() {{
    if (!confirm("Reset all checked items in the assembly guide?")) return;
    boxes.forEach(cb => cb.checked = false);
    saveState();
    syncUI();
  }}

  boxes.forEach(cb => cb.addEventListener("change", () => {{ saveState(); syncUI(); }}));
  loadState();
</script>
</body>
</html>
"""
    with open(OUT_HTML, "w", encoding="utf-8") as f:
        f.write(html)
    print(f"Generated standalone HTML Assembly Guide: {OUT_HTML} ({os.path.getsize(OUT_HTML) // 1024} KB)")


if __name__ == "__main__":
    main()
