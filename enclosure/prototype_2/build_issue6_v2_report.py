"""Compile standalone interactive HTML approval report for Issue 6 (Rev 2: Openable BackCover_Right)
alongside a verified summary of approved Fixes 1–5 already applied to Prototype 2 CAD.

Output:
  enclosure/prototype_2/Issue6_BackPlate_Proposals.html
"""
import os
import base64

HERE = os.path.dirname(os.path.abspath(__file__))
REN_DIR = os.path.join(HERE, "renders")
OUT_REN_DIR = os.path.join(HERE, "output", "renders")
OUT_HTML = os.path.join(HERE, "Issue6_BackPlate_Proposals.html")


def b64(path: str) -> str:
    if not os.path.exists(path):
        raise FileNotFoundError(f"Missing render: {path}")
    with open(path, "rb") as f:
        return "data:image/png;base64," + base64.b64encode(f.read()).decode("ascii")


def main():
    imgs = {
        "asm": b64(os.path.join(OUT_REN_DIR, "assembled_views.png")),
        "exp": b64(os.path.join(OUT_REN_DIR, "exploded_assembly.png")),
        "before": b64(os.path.join(REN_DIR, "issue6_v2_before.png")),
        "optA": b64(os.path.join(REN_DIR, "issue6_v2_optA.png")),
        "optB": b64(os.path.join(REN_DIR, "issue6_v2_optB.png")),
        "optC": b64(os.path.join(REN_DIR, "issue6_v2_optC.png")),
    }

    doc = f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8" />
<meta name="viewport" content="width=device-width, initial-scale=1.0" />
<title>Prototype 2 — Fixes 1–5 Applied &amp; Issue 6 Openable Back Plate Proposals</title>
<style>
  :root {{
    --bg: #f1f5f9;
    --surface: #ffffff;
    --surface-soft: #f8fafc;
    --ink: #0f172a;
    --muted: #475569;
    --border: #dbe3ee;
    --accent: #2563eb;
    --accent-dark: #1d4ed8;
    --accent-soft: #eff6ff;
    --green: #059669;
    --green-soft: #ecfdf5;
    --green-border: #a7f3d0;
    --red: #dc2626;
    --red-soft: #fef2f2;
    --red-border: #fecaca;
    --radius: 14px;
  }}
  * {{ box-sizing: border-box; }}
  body {{
    margin: 0;
    padding-bottom: 100px;
    font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Inter, Helvetica, Arial, sans-serif;
    background: var(--bg);
    color: var(--ink);
    line-height: 1.55;
  }}
  header.hero {{
    background: linear-gradient(135deg, #0f172a 0%, #1e293b 55%, #1e3a5f 100%);
    color: #fff;
    padding: 34px 24px 28px;
    border-bottom: 4px solid #3b82f6;
  }}
  .container {{ max-width: 1220px; margin: 0 auto; padding: 0 20px; }}
  .hero h1 {{ margin: 0 0 8px; font-size: 1.95rem; letter-spacing: -0.02em; }}
  .hero p {{ margin: 0; color: #cbd5e1; max-width: 820px; }}
  .badge-row {{ display: flex; flex-wrap: wrap; gap: 8px; margin-top: 14px; }}
  .badge {{
    background: rgba(255,255,255,0.12);
    border: 1px solid rgba(255,255,255,0.22);
    color: #f8fafc;
    padding: 4px 12px;
    border-radius: 999px;
    font-size: 0.82rem;
    font-weight: 600;
  }}
  .badge.ok {{ background: rgba(16,185,129,0.24); border-color: rgba(52,211,153,0.55); color: #d1fae5; }}
  .badge.info {{ background: rgba(59,130,246,0.25); border-color: rgba(147,197,253,0.55); color: #dbeafe; }}

  main {{ padding: 24px 0 32px; }}
  section.card {{
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: var(--radius);
    padding: 24px 26px;
    margin-bottom: 24px;
    box-shadow: 0 2px 8px rgba(15, 23, 42, 0.04);
  }}
  .card-head {{
    display: flex;
    flex-wrap: wrap;
    justify-content: space-between;
    align-items: center;
    gap: 10px;
    border-bottom: 2px solid var(--bg);
    padding-bottom: 12px;
    margin-bottom: 16px;
  }}
  .card h2 {{ margin: 0; font-size: 1.3rem; }}
  .pill {{
    font-size: 0.78rem;
    font-weight: 700;
    text-transform: uppercase;
    letter-spacing: 0.05em;
    padding: 5px 12px;
    border-radius: 999px;
  }}
  .pill.ok {{ background: var(--green-soft); color: #065f46; border: 1px solid var(--green-border); }}
  .pill.choose {{ background: var(--accent-soft); color: #1e40af; border: 1px solid #bfdbfe; }}

  .applied-grid {{
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(210px, 1fr));
    gap: 12px;
    margin-bottom: 18px;
  }}
  .applied-item {{
    background: var(--green-soft);
    border: 1px solid var(--green-border);
    border-radius: 10px;
    padding: 12px 14px;
    font-size: 0.88rem;
  }}
  .applied-item strong {{ color: #065f46; display: block; margin-bottom: 3px; }}
  .applied-item span {{ color: #14532d; }}

  .preview-grid {{
    display: grid;
    grid-template-columns: 1fr 1fr;
    gap: 16px;
  }}
  @media (max-width: 900px) {{ .preview-grid {{ grid-template-columns: 1fr; }} }}

  .callout {{
    background: var(--accent-soft);
    border: 1px solid #bfdbfe;
    border-left: 4px solid var(--accent);
    border-radius: 10px;
    padding: 13px 16px;
    margin-bottom: 18px;
    font-size: 0.94rem;
    color: #1e3a8a;
  }}
  .before-panel {{
    display: grid;
    grid-template-columns: minmax(320px, 560px) 1fr;
    gap: 20px;
    align-items: center;
    background: var(--surface-soft);
    border: 1px solid var(--border);
    border-radius: 12px;
    padding: 14px;
    margin-bottom: 22px;
  }}
  @media (max-width: 860px) {{ .before-panel {{ grid-template-columns: 1fr; }} }}
  .before-meta h3 {{ margin: 0 0 8px; color: #991b1b; font-size: 1.02rem; }}
  .before-meta p {{ margin: 0 0 8px; font-size: 0.92rem; color: var(--muted); }}
  .before-meta ul {{ margin: 4px 0 0; padding-left: 18px; font-size: 0.9rem; }}
  .before-meta li {{ margin-bottom: 5px; }}

  .render-wrap {{
    position: relative;
    background: #fff;
    border: 1px solid var(--border);
    border-radius: 10px;
    overflow: hidden;
    cursor: zoom-in;
    transition: box-shadow 0.15s, border-color 0.15s;
  }}
  .render-wrap:hover {{ border-color: #93c5fd; box-shadow: 0 4px 14px rgba(37,99,235,0.12); }}
  .render-wrap img {{ display: block; width: 100%; height: auto; }}
  .zoom-hint {{
    position: absolute; right: 8px; bottom: 8px;
    background: rgba(15,23,42,0.74); color: #fff;
    font-size: 0.72rem; font-weight: 600; padding: 3px 8px; border-radius: 6px;
    pointer-events: none;
  }}

  .options-grid {{
    display: grid;
    grid-template-columns: repeat(3, 1fr);
    gap: 16px;
  }}
  @media (max-width: 1020px) {{ .options-grid {{ grid-template-columns: 1fr; }} }}
  .opt-card {{
    display: flex;
    flex-direction: column;
    background: var(--surface-soft);
    border: 2px solid var(--border);
    border-radius: 12px;
    padding: 15px;
    cursor: pointer;
    transition: all 0.16s ease;
  }}
  .opt-card:hover {{ border-color: #93c5fd; background: #fff; }}
  .opt-card.selected {{
    border-color: var(--accent);
    background: #fff;
    box-shadow: 0 6px 20px rgba(37,99,235,0.15);
  }}
  .opt-head {{ display: flex; justify-content: space-between; align-items: center; gap: 8px; margin-bottom: 8px; }}
  .opt-label {{ display: inline-flex; align-items: center; gap: 8px; font-weight: 800; font-size: 1rem; }}
  .radio-circle {{
    width: 18px; height: 18px; border-radius: 50%;
    border: 2px solid #94a3b8; background: #fff;
    display: inline-flex; align-items: center; justify-content: center; flex-shrink: 0;
  }}
  .opt-card.selected .radio-circle {{ border-color: var(--accent); background: var(--accent); }}
  .opt-card.selected .radio-circle::after {{ content: ""; width: 6px; height: 6px; border-radius: 50%; background: #fff; }}
  .rec-badge {{
    background: #dcfce7; color: #166534; border: 1px solid #86efac;
    font-size: 0.72rem; font-weight: 800; text-transform: uppercase; letter-spacing: 0.04em;
    padding: 2px 8px; border-radius: 999px;
  }}
  .opt-subtitle {{ font-size: 0.92rem; font-weight: 700; margin: 0 0 10px; color: #1e293b; }}
  .opt-body {{ font-size: 0.88rem; margin-top: 12px; flex: 1; }}
  .opt-body p {{ margin: 0 0 8px; }}
  .pros-cons {{ display: grid; gap: 6px; font-size: 0.85rem; margin-top: 8px; }}
  .pro {{ color: #065f46; }}
  .con {{ color: #9a3412; }}
  .hw-tag {{
    margin-top: 10px; padding-top: 8px; border-top: 1px dashed var(--border);
    font-size: 0.8rem; color: var(--muted); font-weight: 600;
  }}

  .decision-row {{
    display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between;
    gap: 12px; margin-top: 18px; padding-top: 14px; border-top: 1px solid var(--border);
  }}
  .note-input {{
    flex: 1; min-width: 260px; padding: 9px 12px;
    border: 1px solid var(--border); border-radius: 8px; font-size: 0.89rem; font-family: inherit;
    background: var(--surface-soft);
  }}
  .note-input:focus {{ outline: none; border-color: var(--accent); background: #fff; }}

  pre#summary-preview {{
    background: #0f172a; color: #e2e8f0; padding: 14px 16px; border-radius: 10px;
    font-size: 0.86rem; overflow-x: auto; white-space: pre-wrap; margin: 10px 0 0;
  }}
  .bottom-bar {{
    position: fixed; left: 0; right: 0; bottom: 0; z-index: 40;
    background: rgba(15,23,42,0.96); backdrop-filter: blur(8px); color: #fff;
    border-top: 2px solid #3b82f6; padding: 12px 20px;
  }}
  .bottom-inner {{
    max-width: 1220px; margin: 0 auto; display: flex; flex-wrap: wrap;
    align-items: center; justify-content: space-between; gap: 12px;
  }}
  .btn-primary {{
    appearance: none; border: none; background: var(--accent); color: #fff;
    padding: 9px 18px; border-radius: 9px; font-size: 0.89rem; font-weight: 700; cursor: pointer;
  }}
  .btn-primary:hover {{ background: var(--accent-dark); }}
  .lightbox {{
    display: none; position: fixed; inset: 0; z-index: 100;
    background: rgba(15,23,42,0.88); padding: 24px; align-items: center; justify-content: center; cursor: zoom-out;
  }}
  .lightbox.open {{ display: flex; }}
  .lightbox img {{ max-width: 96vw; max-height: 90vh; border-radius: 10px; background: #fff; }}
  .lightbox-close {{
    position: fixed; top: 16px; right: 22px; background: rgba(255,255,255,0.16); color: #fff;
    border: 1px solid rgba(255,255,255,0.3); border-radius: 8px; padding: 6px 12px; font-weight: 700; cursor: pointer;
  }}
  code {{ background: #e2e8f0; padding: 1px 5px; border-radius: 4px; font-size: 0.87em; }}
</style>
</head>
<body>

<header class="hero">
  <div class="container">
    <h1>Prototype 2 Update — Fixes 1–5 Applied &amp; Issue 6 Back-Plate Concepts</h1>
    <p>
      All 5 approved fixes are now built and verified in <code>enclosure/prototype_2/generate_enclosure.py</code> (0.0 mm³ collisions across all 11 printed parts + 7 hardware models).
      Below are <strong>3 new concepts for Issue 6</strong> where <code>BackCover_Right</code> (the back plate without the ESP32 vents) opens and closes easily so you can plug right into the center USB-C port without touching or re-wiring the ESP32 breakout board.
    </p>
    <div class="badge-row">
      <span class="badge ok">Fixes 1A, 2, 3, 4A, 5 Applied &amp; Audited</span>
      <span class="badge ok">0.0 mm³ Interference Across 18 Solids</span>
      <span class="badge ok">14 Nut-Slot Support Blockers Logged</span>
      <span class="badge info">Issue 6: Choose 1 of 3 Openable Back-Plate Concepts</span>
    </div>
  </div>
</header>

<main class="container">
  <!-- Applied Fixes 1-5 Summary -->
  <section class="card">
    <div class="card-head">
      <h2>Verified Prototype 2 Baseline (Issues 1–5 Applied)</h2>
      <span class="pill ok">PASS &bull; 11 Watertight STLs &bull; 0 Collisions</span>
    </div>
    <div class="applied-grid">
      <div class="applied-item">
        <strong>#1 — Option 1A Applied</strong>
        <span>2 flush Z-axis center splice plates (<code>32&times;11&times;4 mm</code>) with vertical M3&times;10 bolts + alignment pins.</span>
      </div>
      <div class="applied-item">
        <strong>#2 — Corner Slot Fixed</strong>
        <span>Barrel jack raised +8 mm (<code>BJ_Y = 33.0</code>) — full 8.0 mm clear above corner boss.</span>
      </div>
      <div class="applied-item">
        <strong>#3 — Clamp Countersunk</strong>
        <span><code>Barrel_Clamp</code> thickened to 3.6 mm with flush 90° M3 countersinks (0.0 mm² overhang).</span>
      </div>
      <div class="applied-item">
        <strong>#4 — Option 4A Applied</strong>
        <span>Notched BackCovers + extended dovetail feet with click-in detent (slide in/out with back closed).</span>
      </div>
      <div class="applied-item">
        <strong>#5 — Support-Free Nuts</strong>
        <span>2-layer sequential bridge + 2.85 mm height + 45° flare + 14 `.3mf` support blockers logged.</span>
      </div>
    </div>
    <div class="preview-grid">
      <div class="render-wrap" onclick="openLightbox(this)">
        <img src="{imgs['asm']}" alt="Prototype 2 Assembled Views" />
        <span class="zoom-hint">Click to zoom</span>
      </div>
      <div class="render-wrap" onclick="openLightbox(this)">
        <img src="{imgs['exp']}" alt="Prototype 2 Exploded Assembly" />
        <span class="zoom-hint">Click to zoom</span>
      </div>
    </div>
  </section>

  <!-- Issue 6 Rev 2: Openable BackCover_Right -->
  <section class="card">
    <div class="card-head">
      <h2>Issue 6 — Openable Back Plate (<code>BackCover_Right</code>) for Center USB-C Access</h2>
      <span class="pill choose">Choose 1 of 3 Concepts</span>
    </div>

    <div class="callout">
      <strong>Why this is so clean:</strong> Leaving the 63&times;66 mm ESP32 breakout board in its proven horizontal orientation on <code>BackCover_Left</code> puts the USB-C port at <code>X = -7.0 mm</code> — right at the center seam, pointing straight into the wide-open cavity behind <code>BackCover_Right</code> (the back plate <em>without</em> the ESP32 vents). Making <code>BackCover_Right</code> tool-free to open and close gives immediate USB-C, BOOT/EN button, and power-terminal access with <strong>zero ESP32 re-wiring</strong> and keeps the back <strong>100% flush for wall mounting</strong>.
    </div>

    <div class="before-panel">
      <div class="render-wrap" onclick="openLightbox(this)">
        <img src="{imgs['before']}" alt="Issue 6 Current BackCover_Right" />
        <span class="zoom-hint">Click to zoom</span>
      </div>
      <div class="before-meta">
        <h3>Current Setup (4 Screws Holding the Service Plate)</h3>
        <p>When looking at the scoreboard from behind:</p>
        <ul>
          <li><code>BackCover_Left</code> (with the 3 middle ESP32 vents) stays permanently bolted with the breakout board inside.</li>
          <li><code>BackCover_Right</code> (without the ESP32 vents) sits over empty cavity directly in front of the ESP32's USB-C port — currently held on by 4&times; M3 screws.</li>
          <li>All 3 options below preserve the <strong>wall-mount keyhole</strong>, internal <strong>panel clamping ribs</strong>, and <strong>Option 4A foot notch</strong>.</li>
        </ul>
      </div>
    </div>

    <div class="options-grid">
      <!-- Option 6A -->
      <div class="opt-card" data-value="6A" onclick="pick('6A', event)">
        <div class="opt-head">
          <span class="opt-label"><span class="radio-circle"></span>Option 6A</span>
          <span class="rec-badge">Recommended</span>
        </div>
        <div class="opt-subtitle">Top-Hinged Flip-Up Plate + Twin Bottom Quarter-Turn Locks</div>
        <div class="render-wrap" onclick="openLightbox(this, event)">
          <img src="{imgs['optA']}" alt="Option 6A Top-Hinged Flip-Up Cover" />
          <span class="zoom-hint">Zoom</span>
        </div>
        <div class="opt-body">
          <p>Hinge <code>BackCover_Right</code> along its <strong>top edge</strong> with a <code>1.75 mm</code> PLA filament pin so it flips straight UP 105° like a hood. Two flush printed quarter-turn cam locks at the bottom corners lock it shut with a coin or thumbnail — zero screws.</p>
          <div class="pros-cons">
            <div class="pro"><strong>+ Pros:</strong> <strong>Opens even while the stand legs are installed!</strong> (Straight-sided foot notch lifts cleanly up off <code>Foot_Right</code>); top hinge carries wall-mount keyhole load directly into the frame; plate never gets lost; stays flush on a wall.</div>
            <div class="con"><strong>&minus; Cons:</strong> Requires threading one 125 mm snip of 1.75 mm PLA filament into the top hinge knuckles during initial assembly.</div>
          </div>
          <div class="hw-tag">Hardware: 1&times; 125 mm snip of 1.75 mm filament + 2 tiny printed cam locks</div>
        </div>
      </div>

      <!-- Option 6B -->
      <div class="opt-card" data-value="6B" onclick="pick('6B', event)">
        <div class="opt-head">
          <span class="opt-label"><span class="radio-circle"></span>Option 6B</span>
        </div>
        <div class="opt-subtitle">Side-Hinged Cabinet Swing Door + Twin Center Quarter-Turn Locks</div>
        <div class="render-wrap" onclick="openLightbox(this, event)">
          <img src="{imgs['optB']}" alt="Option 6B Side-Hinged Swing Door" />
          <span class="zoom-hint">Zoom</span>
        </div>
        <div class="opt-body">
          <p>Hinge <code>BackCover_Right</code> vertically along its <strong>outer right edge</strong> using a <code>1.75 mm</code> filament pin so it swings outward 110° like a cabinet door, locked flush along the center seam with two printed quarter-turn cam latches.</p>
          <div class="pros-cons">
            <div class="pro"><strong>+ Pros:</strong> Stays open sideways without needing to hold it up; plate never detaches or gets lost; very solid wall-mount support between the outer hinge and top center lock.</div>
            <div class="con"><strong>&minus; Cons:</strong> When tabletop feet are attached, you slide <code>Foot_Right</code> back (1 sec via Option 4A) so the door clears the foot stop when swinging open.</div>
          </div>
          <div class="hw-tag">Hardware: 1&times; 125 mm snip of 1.75 mm filament + 2 tiny printed cam locks</div>
        </div>
      </div>

      <!-- Option 6C -->
      <div class="opt-card" data-value="6C" onclick="pick('6C', event)">
        <div class="opt-head">
          <span class="opt-label"><span class="radio-circle"></span>Option 6C</span>
        </div>
        <div class="opt-subtitle">Hook-and-Slide Bayonet Lift-Off Plate + Edge Thumb Latch</div>
        <div class="render-wrap" onclick="openLightbox(this, event)">
          <img src="{imgs['optC']}" alt="Option 6C Bayonet Lift-Off Plate" />
          <span class="zoom-hint">Zoom</span>
        </div>
        <div class="opt-body">
          <p>Replace the 4 screws with <strong>4 molded L-shaped bayonet hooks</strong> on the inside of <code>BackCover_Right</code> that engage stepped boss slots on <code>Frame_Right</code>, retained by a flush spring thumb latch on the outer edge. Press latch, slide 6 mm sideways, lift completely off.</p>
          <div class="pros-cons">
            <div class="pro"><strong>+ Pros:</strong> Zero hinges &amp; zero extra hardware; plate comes completely off and out of your way while flashing/debugging; gravity pulls hooks tighter when wall-mounted.</div>
            <div class="con"><strong>&minus; Cons:</strong> Requires a slight 6 mm lateral slide (so slide <code>Foot_Right</code> back if installed, or give the bottom notch +6 mm clearance); hooks print vertically off the back plate so need clean print strength.</div>
          </div>
          <div class="hw-tag">Hardware: None (0 screws, 0 pins, 0 separate latch parts)</div>
        </div>
      </div>
    </div>

    <div class="decision-row">
      <div id="status-6" style="font-size:0.9rem;font-weight:700;color:var(--muted);">Select Option 6A, 6B, or 6C above</div>
      <input class="note-input" id="note-6" type="text" placeholder="Optional note for Issue 6 (e.g., prefer snap clips vs. coin quarter-turn locks)..." oninput="refreshUI()" />
    </div>

    <pre id="summary-preview"></pre>
  </section>
</main>

<div class="bottom-bar">
  <div class="bottom-inner">
    <div id="bar-status" style="font-size:0.9rem;font-weight:700;color:#cbd5e1;">Issue 6 selection: Undecided</div>
    <button type="button" class="btn-primary" id="copy-btn" onclick="copySummary()">Copy Issue 6 Approval</button>
  </div>
</div>

<div class="lightbox" id="lightbox" onclick="closeLightbox()">
  <button type="button" class="lightbox-close" onclick="closeLightbox()">Close (Esc)</button>
  <img id="lightbox-img" src="" alt="Zoomed Render" onclick="event.stopPropagation()" />
</div>

<script>
const LABELS = {{
  "6A": "Option 6A — Top-Hinged Flip-Up BackCover_Right + Twin Flush Bottom Quarter-Turn Locks (Recommended)",
  "6B": "Option 6B — Side-Hinged Cabinet Swing BackCover_Right + Twin Center Quarter-Turn Locks",
  "6C": "Option 6C — Hook-and-Slide Bayonet Lift-Off BackCover_Right + Edge Thumb Latch"
}};
let selected = null;

function pick(val, ev) {{
  if (ev && ev.target && ev.target.closest('.render-wrap')) return;
  selected = val;
  document.querySelectorAll('.opt-card').forEach(c => c.classList.toggle('selected', c.dataset.value === val));
  refreshUI();
}}

function summaryText() {{
  const note = (document.getElementById('note-6').value || '').trim();
  const label = selected ? LABELS[selected] : "UNDECIDED";
  return `Prototype 2 — Issue 6 (Openable BackCover_Right) Approval:\\n- Selected: ${{label}}${{note ? "\\n- Note: " + note : ""}}\\n\\nProceed with final Prototype 2 STLs, Bambu Studio .3mf plates (with nut-slot support blockers), and updated assembly guide.`;
}}

function refreshUI() {{
  const st = document.getElementById('status-6');
  const bar = document.getElementById('bar-status');
  if (selected) {{
    st.textContent = "Selected: " + LABELS[selected];
    st.style.color = "var(--accent-dark)";
    bar.textContent = "Ready: " + LABELS[selected];
    bar.style.color = "#6ee7b7";
  }} else {{
    st.textContent = "Select Option 6A, 6B, or 6C above";
    st.style.color = "var(--muted)";
    bar.textContent = "Issue 6 selection: Undecided";
    bar.style.color = "#cbd5e1";
  }}
  document.getElementById('summary-preview').textContent = summaryText();
}}

function copySummary() {{
  const text = summaryText();
  const btn = document.getElementById('copy-btn');
  const done = () => {{
    btn.textContent = "Copied!";
    btn.style.background = "#059669";
    setTimeout(() => {{ btn.textContent = "Copy Issue 6 Approval"; btn.style.background = ""; }}, 1800);
  }};
  if (navigator.clipboard && navigator.clipboard.writeText) {{
    navigator.clipboard.writeText(text).then(done).catch(() => {{
      const ta = document.createElement('textarea'); ta.value = text; document.body.appendChild(ta); ta.select(); document.execCommand('copy'); document.body.removeChild(ta); done();
    }});
  }}
}}

function openLightbox(wrap, ev) {{
  if (ev) ev.stopPropagation();
  const img = wrap.querySelector('img');
  if (!img) return;
  document.getElementById('lightbox-img').src = img.src;
  document.getElementById('lightbox').classList.add('open');
}}
function closeLightbox() {{ document.getElementById('lightbox').classList.remove('open'); }}
document.addEventListener('keydown', e => {{ if (e.key === 'Escape') closeLightbox(); }});
refreshUI();
</script>
</body>
</html>
"""
    with open(OUT_HTML, "w", encoding="utf-8") as f:
        f.write(doc)
    print(f"Wrote {OUT_HTML} ({os.path.getsize(OUT_HTML)/1024:.1f} KB, {len(imgs)} embedded renders)")


if __name__ == "__main__":
    main()
