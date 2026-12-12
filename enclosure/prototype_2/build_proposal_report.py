"""Compile the standalone interactive HTML approval report for Prototype 2 enclosure fixes.

Embeds all 15 3D CAD renders from enclosure/prototype_2/renders/ as base64 data URIs
into enclosure/prototype_2/Prototype2_Solutions_Report.html.
"""
import os
import base64
import html as html_lib

HERE = os.path.dirname(os.path.abspath(__file__))
REN_DIR = os.path.join(HERE, "renders")
OUT_HTML = os.path.join(HERE, "Prototype2_Solutions_Report.html")

REQUIRED_IMAGES = [
    "issue1_before.png", "issue1_optA.png", "issue1_optB.png", "issue1_optC.png",
    "issue2_solution.png",
    "issue3_solution.png",
    "issue4_before.png", "issue4_optA.png", "issue4_optB.png", "issue4_optC.png",
    "issue5_solution.png",
    "issue6_before.png", "issue6_optA.png", "issue6_optB.png", "issue6_optC.png",
]


def b64_img(name: str) -> str:
    path = os.path.join(REN_DIR, name)
    if not os.path.exists(path):
        raise FileNotFoundError(f"Missing render: {path}")
    with open(path, "rb") as f:
        return "data:image/png;base64," + base64.b64encode(f.read()).decode("ascii")


def build_report():
    imgs = {name: b64_img(name) for name in REQUIRED_IMAGES}

    doc = f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8" />
<meta name="viewport" content="width=device-width, initial-scale=1.0" />
<title>Sports Scoreboard Enclosure — Prototype 2 Design Proposals &amp; Approval</title>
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
    --amber: #d97706;
    --amber-soft: #fffbeb;
    --red: #dc2626;
    --red-soft: #fef2f2;
    --red-border: #fecaca;
    --radius: 14px;
  }}

  * {{ box-sizing: border-box; }}
  html {{ scroll-behavior: smooth; }}
  body {{
    margin: 0;
    padding-bottom: 110px;
    font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Inter, Helvetica, Arial, sans-serif;
    background: var(--bg);
    color: var(--ink);
    line-height: 1.55;
  }}

  /* Header */
  header.hero {{
    background: linear-gradient(135deg, #0f172a 0%, #1e293b 55%, #1e3a5f 100%);
    color: #fff;
    padding: 36px 24px 30px;
    border-bottom: 4px solid #3b82f6;
  }}
  .container {{
    max-width: 1220px;
    margin: 0 auto;
    padding: 0 20px;
  }}
  .hero-top {{
    display: flex;
    flex-wrap: wrap;
    justify-content: space-between;
    align-items: flex-start;
    gap: 18px;
  }}
  .hero h1 {{
    margin: 0 0 8px;
    font-size: 2rem;
    letter-spacing: -0.02em;
  }}
  .hero p.subtitle {{
    margin: 0;
    color: #cbd5e1;
    max-width: 760px;
    font-size: 1rem;
  }}
  .badge-row {{
    display: flex;
    flex-wrap: wrap;
    gap: 8px;
    margin-top: 16px;
  }}
  .badge {{
    background: rgba(255,255,255,0.11);
    border: 1px solid rgba(255,255,255,0.22);
    color: #f8fafc;
    padding: 4px 12px;
    border-radius: 999px;
    font-size: 0.82rem;
    font-weight: 600;
  }}
  .badge.ok {{
    background: rgba(16, 185, 129, 0.22);
    border-color: rgba(52, 211, 153, 0.55);
    color: #d1fae5;
  }}
  .badge.info {{
    background: rgba(59, 130, 246, 0.25);
    border-color: rgba(147, 197, 253, 0.55);
    color: #dbeafe;
  }}

  /* Sticky TOC */
  nav.toc {{
    position: sticky;
    top: 0;
    z-index: 30;
    background: rgba(255,255,255,0.96);
    backdrop-filter: blur(8px);
    border-bottom: 1px solid var(--border);
    box-shadow: 0 2px 8px rgba(15, 23, 42, 0.04);
  }}
  nav.toc .container {{
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    justify-content: space-between;
    gap: 10px 16px;
    padding: 10px 20px;
  }}
  .toc-links {{
    display: flex;
    flex-wrap: wrap;
    gap: 6px;
  }}
  .toc-link {{
    display: inline-flex;
    align-items: center;
    gap: 6px;
    text-decoration: none;
    color: var(--muted);
    font-size: 0.84rem;
    font-weight: 600;
    padding: 5px 10px;
    border-radius: 8px;
    border: 1px solid transparent;
    transition: all 0.15s;
  }}
  .toc-link:hover {{
    background: var(--accent-soft);
    color: var(--accent);
    border-color: #bfdbfe;
  }}
  .toc-dot {{
    width: 8px;
    height: 8px;
    border-radius: 50%;
    background: #cbd5e1;
    display: inline-block;
  }}
  .toc-link.decided .toc-dot {{ background: var(--green); }}
  .toc-link.needs-edit .toc-dot {{ background: var(--amber); }}

  .nav-actions {{
    display: flex;
    align-items: center;
    gap: 10px;
  }}
  .progress-pill {{
    font-size: 0.82rem;
    font-weight: 700;
    color: var(--accent);
    background: var(--accent-soft);
    border: 1px solid #bfdbfe;
    padding: 4px 12px;
    border-radius: 999px;
  }}
  .progress-pill.complete {{
    color: #065f46;
    background: var(--green-soft);
    border-color: var(--green-border);
  }}
  .btn-ghost {{
    appearance: none;
    border: 1px solid var(--border);
    background: #fff;
    color: var(--ink);
    padding: 5px 11px;
    border-radius: 8px;
    font-size: 0.82rem;
    font-weight: 600;
    cursor: pointer;
    transition: all 0.15s;
  }}
  .btn-ghost:hover {{
    border-color: var(--accent);
    color: var(--accent);
    background: var(--accent-soft);
  }}

  /* Main content */
  main {{ padding: 26px 0 36px; }}
  .overview-bar {{
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(210px, 1fr));
    gap: 12px;
    margin-bottom: 24px;
  }}
  .kpi {{
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: 12px;
    padding: 14px 16px;
    box-shadow: 0 1px 3px rgba(15, 23, 42, 0.03);
  }}
  .kpi .label {{
    font-size: 0.74rem;
    text-transform: uppercase;
    letter-spacing: 0.06em;
    color: var(--muted);
    font-weight: 700;
  }}
  .kpi .val {{
    font-size: 1.15rem;
    font-weight: 800;
    color: var(--ink);
    margin-top: 3px;
  }}
  .kpi .sub {{
    font-size: 0.82rem;
    color: var(--muted);
    margin-top: 2px;
  }}

  /* Issue sections */
  section.issue {{
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: var(--radius);
    padding: 24px 26px;
    margin-bottom: 24px;
    box-shadow: 0 2px 8px rgba(15, 23, 42, 0.04);
    scroll-margin-top: 66px;
  }}
  .issue-header {{
    display: flex;
    flex-wrap: wrap;
    justify-content: space-between;
    align-items: flex-start;
    gap: 12px;
    border-bottom: 2px solid var(--bg);
    padding-bottom: 14px;
    margin-bottom: 16px;
  }}
  .issue-title-wrap {{
    display: flex;
    align-items: center;
    gap: 12px;
  }}
  .issue-num {{
    width: 34px;
    height: 34px;
    border-radius: 10px;
    background: var(--ink);
    color: #fff;
    font-weight: 800;
    font-size: 1rem;
    display: inline-flex;
    align-items: center;
    justify-content: center;
    flex-shrink: 0;
  }}
  .issue h2 {{
    margin: 0;
    font-size: 1.32rem;
    letter-spacing: -0.015em;
  }}
  .type-pill {{
    display: inline-flex;
    align-items: center;
    gap: 6px;
    font-size: 0.78rem;
    font-weight: 700;
    text-transform: uppercase;
    letter-spacing: 0.05em;
    padding: 5px 12px;
    border-radius: 999px;
  }}
  .type-pill.simple {{
    background: var(--green-soft);
    color: #065f46;
    border: 1px solid var(--green-border);
  }}
  .type-pill.complex {{
    background: var(--accent-soft);
    color: #1e40af;
    border: 1px solid #bfdbfe;
  }}

  .problem-box {{
    background: var(--red-soft);
    border: 1px solid var(--red-border);
    border-left: 4px solid var(--red);
    border-radius: 10px;
    padding: 13px 16px;
    margin-bottom: 18px;
    font-size: 0.94rem;
    color: #7f1d1d;
  }}
  .problem-box strong {{ color: #991b1b; }}
  .problem-box code {{
    background: rgba(255,255,255,0.75);
    color: #7f1d1d;
    padding: 1px 5px;
    border-radius: 4px;
    font-size: 0.86em;
  }}

  /* Before card for complex issues */
  .before-panel {{
    display: grid;
    grid-template-columns: minmax(280px, 460px) 1fr;
    gap: 20px;
    align-items: center;
    background: var(--surface-soft);
    border: 1px solid var(--border);
    border-radius: 12px;
    padding: 14px;
    margin-bottom: 20px;
  }}
  @media (max-width: 820px) {{
    .before-panel {{ grid-template-columns: 1fr; }}
  }}
  .before-panel .before-meta h3 {{
    margin: 0 0 8px;
    font-size: 1rem;
    color: #991b1b;
  }}
  .before-panel .before-meta p {{
    margin: 0 0 8px;
    font-size: 0.92rem;
    color: var(--muted);
  }}
  .before-panel .before-meta ul {{
    margin: 6px 0 0;
    padding-left: 18px;
    font-size: 0.9rem;
    color: var(--ink);
  }}

  /* Render images */
  .render-wrap {{
    position: relative;
    background: #fff;
    border: 1px solid var(--border);
    border-radius: 10px;
    overflow: hidden;
    cursor: zoom-in;
    transition: box-shadow 0.15s, border-color 0.15s;
  }}
  .render-wrap:hover {{
    border-color: #93c5fd;
    box-shadow: 0 4px 14px rgba(37, 99, 235, 0.12);
  }}
  .render-wrap img {{
    display: block;
    width: 100%;
    height: auto;
  }}
  .zoom-hint {{
    position: absolute;
    right: 8px;
    bottom: 8px;
    background: rgba(15, 23, 42, 0.72);
    color: #fff;
    font-size: 0.72rem;
    font-weight: 600;
    padding: 3px 8px;
    border-radius: 6px;
    pointer-events: none;
    opacity: 0.85;
  }}

  /* Simple fix details */
  .simple-details {{
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(260px, 1fr));
    gap: 14px;
    margin-top: 16px;
  }}
  .detail-card {{
    background: var(--surface-soft);
    border: 1px solid var(--border);
    border-radius: 10px;
    padding: 13px 15px;
    font-size: 0.91rem;
  }}
  .detail-card h4 {{
    margin: 0 0 6px;
    font-size: 0.82rem;
    text-transform: uppercase;
    letter-spacing: 0.05em;
    color: var(--muted);
  }}
  .detail-card p, .detail-card ul {{
    margin: 0;
    padding-left: 0;
  }}
  .detail-card ul {{ padding-left: 18px; }}
  .detail-card li {{ margin-bottom: 4px; }}

  /* 3-option grid */
  .options-grid {{
    display: grid;
    grid-template-columns: repeat(3, 1fr);
    gap: 16px;
  }}
  @media (max-width: 1020px) {{
    .options-grid {{ grid-template-columns: 1fr; }}
  }}
  .opt-card {{
    display: flex;
    flex-direction: column;
    background: var(--surface-soft);
    border: 2px solid var(--border);
    border-radius: 12px;
    padding: 14px;
    transition: all 0.16s ease;
    cursor: pointer;
    position: relative;
  }}
  .opt-card:hover {{
    border-color: #93c5fd;
    background: #fff;
  }}
  .opt-card.selected {{
    border-color: var(--accent);
    background: #fff;
    box-shadow: 0 6px 20px rgba(37, 99, 235, 0.14);
  }}
  .opt-head {{
    display: flex;
    justify-content: space-between;
    align-items: center;
    gap: 8px;
    margin-bottom: 10px;
  }}
  .opt-label {{
    display: inline-flex;
    align-items: center;
    gap: 8px;
    font-weight: 800;
    font-size: 1rem;
    color: var(--ink);
  }}
  .radio-circle {{
    width: 18px;
    height: 18px;
    border-radius: 50%;
    border: 2px solid #94a3b8;
    display: inline-flex;
    align-items: center;
    justify-content: center;
    flex-shrink: 0;
    background: #fff;
  }}
  .opt-card.selected .radio-circle {{
    border-color: var(--accent);
    background: var(--accent);
  }}
  .opt-card.selected .radio-circle::after {{
    content: "";
    width: 6px;
    height: 6px;
    border-radius: 50%;
    background: #fff;
  }}
  .rec-badge {{
    background: #dcfce7;
    color: #166534;
    border: 1px solid #86efac;
    font-size: 0.72rem;
    font-weight: 800;
    text-transform: uppercase;
    letter-spacing: 0.04em;
    padding: 2px 8px;
    border-radius: 999px;
  }}
  .opt-subtitle {{
    font-size: 0.9rem;
    font-weight: 700;
    color: #1e293b;
    margin: 0 0 10px;
  }}
  .opt-body {{
    font-size: 0.88rem;
    color: var(--muted);
    margin-top: 12px;
    flex: 1;
  }}
  .opt-body p {{ margin: 0 0 8px; color: var(--ink); }}
  .pros-cons {{
    display: grid;
    gap: 6px;
    margin-top: 8px;
    font-size: 0.85rem;
  }}
  .pro {{ color: #065f46; }}
  .con {{ color: #9a3412; }}
  .hw-tag {{
    margin-top: 10px;
    padding-top: 8px;
    border-top: 1px dashed var(--border);
    font-size: 0.8rem;
    color: var(--muted);
    font-weight: 600;
  }}

  /* Decision bar inside each issue */
  .decision-row {{
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
    margin-top: 16px;
    padding-top: 14px;
    border-top: 1px solid var(--border);
  }}
  .simple-toggle {{
    display: flex;
    gap: 8px;
  }}
  .toggle-btn {{
    appearance: none;
    border: 2px solid var(--border);
    background: #fff;
    color: var(--ink);
    padding: 8px 14px;
    border-radius: 9px;
    font-size: 0.88rem;
    font-weight: 700;
    cursor: pointer;
    transition: all 0.15s;
  }}
  .toggle-btn:hover {{ border-color: #94a3b8; }}
  .toggle-btn.active-approve {{
    background: var(--green-soft);
    border-color: var(--green);
    color: #065f46;
  }}
  .toggle-btn.active-changes {{
    background: var(--amber-soft);
    border-color: var(--amber);
    color: #92400e;
  }}
  .note-input {{
    flex: 1;
    min-width: 240px;
    padding: 8px 12px;
    border: 1px solid var(--border);
    border-radius: 8px;
    font-size: 0.88rem;
    font-family: inherit;
    background: var(--surface-soft);
  }}
  .note-input:focus {{
    outline: none;
    border-color: var(--accent);
    background: #fff;
  }}

  /* Summary preview box */
  section.summary-card {{
    background: var(--surface);
    border: 1px solid var(--border);
    border-radius: var(--radius);
    padding: 20px 24px;
    margin-top: 10px;
  }}
  section.summary-card h3 {{
    margin: 0 0 8px;
    font-size: 1.05rem;
  }}
  pre#summary-preview {{
    background: #0f172a;
    color: #e2e8f0;
    padding: 14px 16px;
    border-radius: 10px;
    font-size: 0.85rem;
    overflow-x: auto;
    white-space: pre-wrap;
    margin: 10px 0 0;
  }}

  /* Sticky bottom approval bar */
  .bottom-bar {{
    position: fixed;
    left: 0;
    right: 0;
    bottom: 0;
    z-index: 40;
    background: rgba(15, 23, 42, 0.96);
    backdrop-filter: blur(8px);
    color: #fff;
    border-top: 2px solid #3b82f6;
    padding: 12px 20px;
    box-shadow: 0 -6px 24px rgba(15, 23, 42, 0.22);
  }}
  .bottom-inner {{
    max-width: 1220px;
    margin: 0 auto;
    display: flex;
    flex-wrap: wrap;
    align-items: center;
    justify-content: space-between;
    gap: 12px;
  }}
  .chip-row {{
    display: flex;
    flex-wrap: wrap;
    gap: 6px;
  }}
  .chip {{
    font-size: 0.78rem;
    font-weight: 700;
    padding: 4px 9px;
    border-radius: 7px;
    background: rgba(255,255,255,0.1);
    color: #cbd5e1;
    border: 1px solid rgba(255,255,255,0.16);
  }}
  .chip.set {{
    background: rgba(16, 185, 129, 0.24);
    color: #d1fae5;
    border-color: rgba(52, 211, 153, 0.5);
  }}
  .chip.warn {{
    background: rgba(245, 158, 11, 0.24);
    color: #fef3c7;
    border-color: rgba(251, 191, 36, 0.5);
  }}
  .bar-btns {{
    display: flex;
    gap: 8px;
    align-items: center;
  }}
  .btn-primary {{
    appearance: none;
    border: none;
    background: var(--accent);
    color: #fff;
    padding: 9px 16px;
    border-radius: 9px;
    font-size: 0.88rem;
    font-weight: 700;
    cursor: pointer;
    transition: background 0.15s;
  }}
  .btn-primary:hover {{ background: var(--accent-dark); }}
  .btn-secondary {{
    appearance: none;
    border: 1px solid rgba(255,255,255,0.28);
    background: rgba(255,255,255,0.1);
    color: #fff;
    padding: 9px 13px;
    border-radius: 9px;
    font-size: 0.84rem;
    font-weight: 600;
    cursor: pointer;
  }}
  .btn-secondary:hover {{ background: rgba(255,255,255,0.2); }}

  /* Lightbox modal */
  .lightbox {{
    display: none;
    position: fixed;
    inset: 0;
    z-index: 100;
    background: rgba(15, 23, 42, 0.88);
    padding: 24px;
    align-items: center;
    justify-content: center;
    cursor: zoom-out;
  }}
  .lightbox.open {{ display: flex; }}
  .lightbox img {{
    max-width: 96vw;
    max-height: 90vh;
    border-radius: 10px;
    background: #fff;
    box-shadow: 0 20px 60px rgba(0,0,0,0.5);
  }}
  .lightbox-close {{
    position: fixed;
    top: 16px;
    right: 22px;
    background: rgba(255,255,255,0.16);
    color: #fff;
    border: 1px solid rgba(255,255,255,0.3);
    border-radius: 8px;
    padding: 6px 12px;
    font-weight: 700;
    cursor: pointer;
  }}
  code {{
    background: #e2e8f0;
    padding: 1px 5px;
    border-radius: 4px;
    font-size: 0.87em;
  }}
</style>
</head>
<body>

<header class="hero">
  <div class="container">
    <div class="hero-top">
      <div>
        <h1>Sports Scoreboard Enclosure — Prototype 2 Design Proposals</h1>
        <p class="subtitle">
          Visual engineering review for all 6 assembly issues found in Prototype 1 (archived safely in <code>enclosure/prototype_1/</code>).
          Inspect the 3D CAD renders below, pick your preferred solutions, and copy your approval summary back to chat to generate the Prototype 2 STLs &amp; Bambu Studio <code>.3mf</code> project.
        </p>
      </div>
    </div>
    <div class="badge-row">
      <span class="badge info">6 Assembly Issues Addressed</span>
      <span class="badge ok">3 Simple Fixes (Issues 2, 3, 5)</span>
      <span class="badge info">3 Multi-Option Decisions (Issues 1, 4, 6)</span>
      <span class="badge">M3 Screws + M3 Hex Nuts Kept</span>
      <span class="badge">Tabletop + Wall Mount Preserved</span>
      <span class="badge ok">0.0 mm³ Verified Breakout Clearances</span>
    </div>
  </div>
</header>

<nav class="toc">
  <div class="container">
    <div class="toc-links">
      <a class="toc-link" id="nav-1" href="#issue-1"><span class="toc-dot"></span>#1 Frame Seam (3)</a>
      <a class="toc-link" id="nav-2" href="#issue-2"><span class="toc-dot"></span>#2 Power Corner (1)</a>
      <a class="toc-link" id="nav-3" href="#issue-3"><span class="toc-dot"></span>#3 Clamp Chamfers (1)</a>
      <a class="toc-link" id="nav-4" href="#issue-4"><span class="toc-dot"></span>#4 Stand Legs (3)</a>
      <a class="toc-link" id="nav-5" href="#issue-5"><span class="toc-dot"></span>#5 Nut Supports (1)</a>
      <a class="toc-link" id="nav-6" href="#issue-6"><span class="toc-dot"></span>#6 USB Access (3)</a>
    </div>
    <div class="nav-actions">
      <span class="progress-pill" id="progress-pill">0 / 6 decided</span>
      <button class="btn-ghost" type="button" onclick="selectAllRecommended()">Select All Recommended</button>
    </div>
  </div>
</nav>

<main class="container">
  <div class="overview-bar">
    <div class="kpi">
      <div class="label">Prototype 1 Archive</div>
      <div class="val">Saved &amp; Frozen</div>
      <div class="sub"><code>enclosure/prototype_1/</code></div>
    </div>
    <div class="kpi">
      <div class="label">Fastener Hardware</div>
      <div class="val">M3 Screws &amp; Nuts</div>
      <div class="sub">Brass heat-set inserts deferred to Proto 3</div>
    </div>
    <div class="kpi">
      <div class="label">Printer Target</div>
      <div class="val">Bambu Lab P1S</div>
      <div class="sub">0.4 mm nozzle, PLA, 4-bed layout kept</div>
    </div>
    <div class="kpi">
      <div class="label">How to Inspect</div>
      <div class="val">Click Any 3D Render</div>
      <div class="sub">Opens full-screen zoom lightbox</div>
    </div>
  </div>

  <!-- =================================================================== -->
  <!-- ISSUE 1 (COMPLICATED — 3 OPTIONS)                                   -->
  <!-- =================================================================== -->
  <section class="issue" id="issue-1">
    <div class="issue-header">
      <div class="issue-title-wrap">
        <span class="issue-num">1</span>
        <h2>Joining the Two Frame Halves Across the Center Seam</h2>
      </div>
      <span class="type-pill complex">Complex Fix &bull; Choose 1 of 3 Options</span>
    </div>

    <div class="problem-box">
      <strong>Prototype 1 Root Cause:</strong> The inner back-cover screw bosses sit at <code>X = ±26.0 mm</code> (edges at <code>X = ±20.5 mm</code>) directly in line with the horizontal center seam flange (<code>X = -8.5..+8.5 mm</code>). That leaves only a <strong>12.0 mm gap</strong> — too short to insert a 15 mm M3 screw horizontally and completely blocking an L-shaped hex key.
    </div>

    <div class="before-panel">
      <div class="render-wrap" onclick="openLightbox(this)">
        <img src="{imgs['issue1_before.png']}" alt="Issue 1 Prototype 1 Before" />
        <span class="zoom-hint">Click to zoom</span>
      </div>
      <div class="before-meta">
        <h3>Why Prototype 1 Was Impossible to Bolt</h3>
        <p>Both top and bottom center seam joints suffered the exact same geometry trap:</p>
        <ul>
          <li>Center seam flange spans <code>17.0 mm</code> (<code>X = -8.5..+8.5</code>).</li>
          <li>Adjacent BackCover boss starts at <code>X = -20.5 mm</code> — only <strong>12.0 mm</strong> of open space.</li>
          <li>An M3&times;12+ socket head screw is <code>15+ mm</code> long before even adding a hex key.</li>
        </ul>
      </div>
    </div>

    <div class="options-grid">
      <!-- Option 1A -->
      <div class="opt-card" data-issue="1" data-value="1A" onclick="pickOption(1, '1A', event)">
        <div class="opt-head">
          <span class="opt-label"><span class="radio-circle"></span>Option 1A</span>
          <span class="rec-badge">Recommended</span>
        </div>
        <div class="opt-subtitle">Rear-Access Vertical Splice Plates (Z-Axis Bolts)</div>
        <div class="render-wrap" onclick="openLightbox(this, event)">
          <img src="{imgs['issue1_optA.png']}" alt="Option 1A Vertical Splice Plates" />
          <span class="zoom-hint">Zoom</span>
        </div>
        <div class="opt-body">
          <p>Eliminate horizontal seam bolts completely. Keep the 2 alignment pins and drop two compact 3D-printed splice plates (<code>34&times;11&times;4 mm</code>, top &amp; bottom) straight onto the seam from the open back, bolting straight down along <strong>+Z</strong> into support-free nut traps in each half.</p>
          <div class="pros-cons">
            <div class="pro"><strong>+ Pros:</strong> 100% unobstructed straight-down screwdriver access; huge bending stiffness across the center seam; BackCover bosses stay right near the seam.</div>
            <div class="con"><strong>&minus; Cons:</strong> Adds 2 tiny printed splice bars and 2 extra M3&times;10 screws + nuts (4 center fasteners instead of 2).</div>
          </div>
          <div class="hw-tag">Hardware: 4&times; M3&times;10 flat-head + 4&times; M3 nuts &bull; Prints flat, 0 supports</div>
        </div>
      </div>

      <!-- Option 1B -->
      <div class="opt-card" data-issue="1" data-value="1B" onclick="pickOption(1, '1B', event)">
        <div class="opt-head">
          <span class="opt-label"><span class="radio-circle"></span>Option 1B</span>
        </div>
        <div class="opt-subtitle">Relocated Bosses + Slim Horizontal Seam Bolt</div>
        <div class="render-wrap" onclick="openLightbox(this, event)">
          <img src="{imgs['issue1_optB.png']}" alt="Option 1B Relocated Bosses" />
          <span class="zoom-hint">Zoom</span>
        </div>
        <div class="opt-body">
          <p>Shift the inner BackCover bosses outward from <code>X = ±26 mm</code> to <code>X = ±54 mm</code> and slim the center seam flange from <code>17 mm</code> down to <code>11 mm</code> (<code>X = -5.5..+5.5</code>), creating a wide-open <strong>43 mm tool corridor</strong> so an M3&times;12 bolt and hex key fit easily.</p>
          <div class="pros-cons">
            <div class="pro"><strong>+ Pros:</strong> Zero new printed parts; keeps exact 2-bolt count; pulls Left &amp; Right halves directly together in pure tension.</div>
            <div class="con"><strong>&minus; Cons:</strong> Still involves turning a hex key sideways inside the 24 mm cavity; inner BackCover screws sit farther from the center seam.</div>
          </div>
          <div class="hw-tag">Hardware: 2&times; M3&times;12 + 2&times; M3 nuts &bull; Zero extra parts</div>
        </div>
      </div>

      <!-- Option 1C -->
      <div class="opt-card" data-issue="1" data-value="1C" onclick="pickOption(1, '1C', event)">
        <div class="opt-head">
          <span class="opt-label"><span class="radio-circle"></span>Option 1C</span>
        </div>
        <div class="opt-subtitle">Z-Axis Tapered Bow-Tie Locking Keys (Zero Screws)</div>
        <div class="render-wrap" onclick="openLightbox(this, event)">
          <img src="{imgs['issue1_optC.png']}" alt="Option 1C Tapered Bow-Tie Key" />
          <span class="zoom-hint">Zoom</span>
        </div>
        <div class="opt-body">
          <p>Replace center screws with two 3D-printed hourglass bow-tie keys (top &amp; bottom) that press straight down along <strong>+Z</strong> into matching pockets spanning both frame halves. A subtle 1.5° taper wedges the seam tightly shut, and the BackCover traps the keys flush once bolted on.</p>
          <div class="pros-cons">
            <div class="pro"><strong>+ Pros:</strong> Fastest tool-free frame join; eliminates 2 screws + 2 nuts; self-centering wedge pulls the front bezel seam tight.</div>
            <div class="con"><strong>&minus; Cons:</strong> Fit relies on tight PLA tolerances (<code>±0.15 mm</code>); slightly less pull-apart strength than steel M3 bolts if dropped.</div>
          </div>
          <div class="hw-tag">Hardware: 0 center screws/nuts &bull; 2 small printed bow-tie keys</div>
        </div>
      </div>
    </div>

    <div class="decision-row">
      <div id="status-1" style="font-size:0.88rem;font-weight:700;color:var(--muted);">No option selected yet</div>
      <input class="note-input" id="note-1" type="text" placeholder="Optional note for Issue 1 (e.g., tweaks, preferred screw length)..." oninput="refreshUI()" />
    </div>
  </section>

  <!-- =================================================================== -->
  <!-- ISSUE 2 (SIMPLE — 1 SOLUTION)                                       -->
  <!-- =================================================================== -->
  <section class="issue" id="issue-2">
    <div class="issue-header">
      <div class="issue-title-wrap">
        <span class="issue-num">2</span>
        <h2>Power-Jack Corner Boss Nut Slot Blocked</h2>
      </div>
      <span class="type-pill simple">Simple Fix &bull; 1 Proposed Solution</span>
    </div>

    <div class="problem-box">
      <strong>Prototype 1 Root Cause:</strong> The lower-right BackCover corner boss at <code>(122.8, 9.5)</code> opened its nut slot along <code>+Y</code> (<code>Y = 9.5..17.5</code>) — ramming straight into the barrel jack cradle's bottom side wall (<code>cradle_side_bot</code> at <code>Y = 15.0..17.6</code>, because <code>BJ_Y = 25.0</code>) and pinching against <code>lug1</code> (<code>Y = 8.4..16.8</code>).
    </div>

    <div class="render-wrap" onclick="openLightbox(this)">
      <img src="{imgs['issue2_solution.png']}" alt="Issue 2 Before and After" />
      <span class="zoom-hint">Click to zoom</span>
    </div>

    <div class="simple-details">
      <div class="detail-card">
        <h4>Proposed Fix</h4>
        <p>Raise the barrel jack centerline by <strong>+8.0 mm</strong> (<code>BJ_Y: 25.0 &rarr; 33.0 mm</code>). This keeps the jack neatly in the lower-right side wall while opening a full <strong>8.0 mm clear channel</strong> between the corner boss (<code>Y = 15.0</code>) and the cradle wall (<code>Y = 23.0</code>) — and still leaves <code>9.4 mm</code> clear below the right clamping rib (<code>Y = 58.0</code>).</p>
      </div>
      <div class="detail-card">
        <h4>Hardware &amp; Printability Impact</h4>
        <ul>
          <li>Zero extra parts — uses the exact same green barrel jack &amp; M3 hardware.</li>
          <li>Barrel clamp shifts up +8 mm automatically with <code>BJ_Y</code>.</li>
          <li>Combined with Issue 5's flared entry, the corner nut drops right in effortlessly.</li>
        </ul>
      </div>
    </div>

    <div class="decision-row">
      <div class="simple-toggle">
        <button type="button" class="toggle-btn" id="btn-2-approve" onclick="pickSimple(2, 'Approved')">&#10003; Approve Fix</button>
        <button type="button" class="toggle-btn" id="btn-2-changes" onclick="pickSimple(2, 'Needs Changes')">&#9998; Request Tweaks</button>
      </div>
      <input class="note-input" id="note-2" type="text" placeholder="Optional note for Issue 2..." oninput="refreshUI()" />
    </div>
  </section>

  <!-- =================================================================== -->
  <!-- ISSUE 3 (SIMPLE — 1 SOLUTION)                                       -->
  <!-- =================================================================== -->
  <section class="issue" id="issue-3">
    <div class="issue-header">
      <div class="issue-title-wrap">
        <span class="issue-num">3</span>
        <h2>Power-Jack Clamp Missing Chamfered Countersink Holes</h2>
      </div>
      <span class="type-pill simple">Simple Fix &bull; 1 Proposed Solution</span>
    </div>

    <div class="problem-box">
      <strong>Prototype 1 Root Cause:</strong> <code>Barrel_Clamp</code> was modeled with straight <code>Ø3.4 mm</code> through-holes in a <code>3.2 mm</code> strap with no countersink cones, leaving flat-head M3 screw heads protruding ~1.8 mm proud above <code>Z = 37.7</code> toward <code>BackCover_Right</code>.
    </div>

    <div class="render-wrap" onclick="openLightbox(this)">
      <img src="{imgs['issue3_solution.png']}" alt="Issue 3 Before and After" />
      <span class="zoom-hint">Click to zoom</span>
    </div>

    <div class="simple-details">
      <div class="detail-card">
        <h4>Proposed Fix</h4>
        <p>Bump the clamp strap thickness slightly from <code>3.2 mm &rarr; 3.6 mm</code> (matching <code>BACK_T</code>, still leaving <code>2.9 mm</code> clear to <code>BackCover_Right</code>) and add <strong>90° (45°-wall) M3 countersink chamfers</strong> (<code>Ø3.4 &rarr; Ø6.6 mm</code>, <code>1.9 mm</code> deep) on both bolt holes so flat-head M3 screws sit 100% flush.</p>
      </div>
      <div class="detail-card">
        <h4>Hardware &amp; Printability Impact</h4>
        <ul>
          <li><code>Barrel_Clamp</code> prints upside-down on the PEI plate, so the 45° countersink cones grow upward self-supporting with <strong>0.0 mm² overhang</strong> (zero supports!).</li>
          <li>Same 2&times; M3&times;10 flat-head screws sit completely flush with <code>1.7 mm</code> solid bearing wall underneath.</li>
        </ul>
      </div>
    </div>

    <div class="decision-row">
      <div class="simple-toggle">
        <button type="button" class="toggle-btn" id="btn-3-approve" onclick="pickSimple(3, 'Approved')">&#10003; Approve Fix</button>
        <button type="button" class="toggle-btn" id="btn-3-changes" onclick="pickSimple(3, 'Needs Changes')">&#9998; Request Tweaks</button>
      </div>
      <input class="note-input" id="note-3" type="text" placeholder="Optional note for Issue 3..." oninput="refreshUI()" />
    </div>
  </section>

  <!-- =================================================================== -->
  <!-- ISSUE 4 (COMPLICATED — 3 OPTIONS)                                   -->
  <!-- =================================================================== -->
  <section class="issue" id="issue-4">
    <div class="issue-header">
      <div class="issue-title-wrap">
        <span class="issue-num">4</span>
        <h2>Adding / Removing Stand Legs Without Unscrewing the Back</h2>
      </div>
      <span class="type-pill complex">Complex Fix &bull; Choose 1 of 3 Options</span>
    </div>

    <div class="problem-box">
      <strong>Prototype 1 Root Cause:</strong> The bottom dovetail slots in <code>Frame_Left</code> and <code>Frame_Right</code> open at the rear of the frame (<code>Z = 41.0</code>), but <code>BackCover_Left</code> and <code>BackCover_Right</code> extend solidly all the way down to <code>Y = 0</code> (<code>Z = 41.0..44.6</code>) — walling off the slot mouth so you have to unscrew the back cover to add or remove the feet.
    </div>

    <div class="before-panel">
      <div class="render-wrap" onclick="openLightbox(this)">
        <img src="{imgs['issue4_before.png']}" alt="Issue 4 Prototype 1 Before" />
        <span class="zoom-hint">Click to zoom</span>
      </div>
      <div class="before-meta">
        <h3>Why Prototype 1 Required Unscrewing the Back</h3>
        <p>The dovetail tongue enters from the rear, straight into the solid bottom rim of the back cover:</p>
        <ul>
          <li>Frame dovetail cutout spans <code>Y = 0..3.2 mm</code> at <code>X = ±84 mm</code>.</li>
          <li>Solid BackCover spans <code>Y = 0..136.6 mm</code>, capping the rear entry completely.</li>
          <li>Switching between tabletop and wall-mount meant taking out 8 screws every time.</li>
        </ul>
      </div>
    </div>

    <div class="options-grid">
      <!-- Option 4A -->
      <div class="opt-card" data-issue="4" data-value="4A" onclick="pickOption(4, '4A', event)">
        <div class="opt-head">
          <span class="opt-label"><span class="radio-circle"></span>Option 4A</span>
          <span class="rec-badge">Recommended</span>
        </div>
        <div class="opt-subtitle">Notched BackCover + Detent-Lock Slide-In Dovetail</div>
        <div class="render-wrap" onclick="openLightbox(this, event)">
          <img src="{imgs['issue4_optA.png']}" alt="Option 4A Notched Dovetail" />
          <span class="zoom-hint">Zoom</span>
        </div>
        <div class="opt-body">
          <p>Cut matching dovetail pass-through notches in the bottom edge of <code>BackCover_Left</code> &amp; <code>BackCover_Right</code> (<code>Y = 0..3.4 mm</code>) and extend the foot tongue by <code>3.6 mm</code> with a subtle <strong>click-in detent bump</strong> so each foot slides right in/out from behind while the back cover stays bolted shut.</p>
          <div class="pros-cons">
            <div class="pro"><strong>+ Pros:</strong> Keeps Prototype 1's super-stable 7° wide-base feet; zero extra hardware; back stays 100% flush for wall mounting when slid off.</div>
            <div class="con"><strong>&minus; Cons:</strong> Loose feet need to be stored separately when hanging on a wall.</div>
          </div>
          <div class="hw-tag">Hardware: None &bull; Minimal change to proven Frame &amp; Feet</div>
        </div>
      </div>

      <!-- Option 4B -->
      <div class="opt-card" data-issue="4" data-value="4B" onclick="pickOption(4, '4B', event)">
        <div class="opt-head">
          <span class="opt-label"><span class="radio-circle"></span>Option 4B</span>
        </div>
        <div class="opt-subtitle">Bottom-Up Snap-On Clip Feet (Zero Cover Cutout)</div>
        <div class="render-wrap" onclick="openLightbox(this, event)">
          <img src="{imgs['issue4_optB.png']}" alt="Option 4B Snap-On Clip Feet" />
          <span class="zoom-hint">Zoom</span>
        </div>
        <div class="opt-body">
          <p>Replace the sliding dovetail with two recessed latch windows in the bottom frame wall. Each foot has two compliant PLA snap hooks that push straight up from underneath and click into place in 1 second — without touching or notching the back cover at all.</p>
          <div class="pros-cons">
            <div class="pro"><strong>+ Pros:</strong> Zero changes to BackCover; attaches/removes straight from underneath without sliding; very forgiving of tolerances.</div>
            <div class="con"><strong>&minus; Cons:</strong> PLA snap clips can gradually relax after dozens of cycles (easy to reprint a foot); requires reaching inside or squeezing clips to detach firmly.</div>
          </div>
          <div class="hw-tag">Hardware: None &bull; Prints flat on side for strong hook grain</div>
        </div>
      </div>

      <!-- Option 4C -->
      <div class="opt-card" data-issue="4" data-value="4C" onclick="pickOption(4, '4C', event)">
        <div class="opt-head">
          <span class="opt-label"><span class="radio-circle"></span>Option 4C</span>
        </div>
        <div class="opt-subtitle">Integrated Fold-Out Kickstands in BackCover</div>
        <div class="render-wrap" onclick="openLightbox(this, event)">
          <img src="{imgs['issue4_optC.png']}" alt="Option 4C Fold-Out Kickstands" />
          <span class="zoom-hint">Zoom</span>
        </div>
        <div class="opt-body">
          <p>Eliminate separate loose feet entirely: recess two slim fold-out kickstands flush into pockets on <code>BackCover_Left</code> &amp; <code>BackCover_Right</code>, pivoting on a snip of <code>1.75 mm</code> PLA filament with a built-in mechanical stop. Flip out for tabletop mode; fold flat for wall mounting.</p>
          <div class="pros-cons">
            <div class="pro"><strong>+ Pros:</strong> Always attached — zero loose parts to lose; instant 1-second switch between tabletop and wall-mount; completely flush when folded.</div>
            <div class="con"><strong>&minus; Cons:</strong> No forward-extending front toe, so slightly less resistance if bumped from behind; requires threading two short filament hinge pins.</div>
          </div>
          <div class="hw-tag">Hardware: 2&times; 20 mm snips of 1.75 mm PLA filament (no metal pins)</div>
        </div>
      </div>
    </div>

    <div class="decision-row">
      <div id="status-4" style="font-size:0.88rem;font-weight:700;color:var(--muted);">No option selected yet</div>
      <input class="note-input" id="note-4" type="text" placeholder="Optional note for Issue 4 (e.g., desired tilt angle)..." oninput="refreshUI()" />
    </div>
  </section>

  <!-- =================================================================== -->
  <!-- ISSUE 5 (SIMPLE — 1 SOLUTION)                                       -->
  <!-- =================================================================== -->
  <section class="issue" id="issue-5">
    <div class="issue-header">
      <div class="issue-title-wrap">
        <span class="issue-num">5</span>
        <h2>Eliminating Trapped Supports Inside Nut Slots</h2>
      </div>
      <span class="type-pill simple">Simple Fix &bull; 1 Proposed Solution</span>
    </div>

    <div class="problem-box">
      <strong>Prototype 1 Root Cause:</strong> Because <code>Frame_Left</code> and <code>Frame_Right</code> enabled global tree supports (<code>support_threshold_angle = 30°</code>) to support the boss undersides at <code>Z = 18.0</code>, Bambu Studio also grew support branches straight into every tiny <code>2.7 &times; 5.75 mm</code> horizontal nut slot because the vertical <code>Ø3.4 mm</code> screw hole created an unsupported circular overhang in the flat slot ceiling.
    </div>

    <div class="render-wrap" onclick="openLightbox(this)">
      <img src="{imgs['issue5_solution.png']}" alt="Issue 5 Before and After Cutaway" />
      <span class="zoom-hint">Click to zoom</span>
    </div>

    <div class="simple-details">
      <div class="detail-card">
        <h4>Proposed Fix (Geometry + Slicer)</h4>
        <ul>
          <li><strong>2-Layer Sequential Bridge (Prusa/Voron trick):</strong> Add a <code>0.20 mm</code> parallel bridge slot followed by a <code>0.20 mm</code> perpendicular square step above the hex nut ceiling — eliminates floating circular overhangs while keeping a 100% flat nut bearing roof and zero membrane to drill out!</li>
          <li><strong>Easier Nut Loading:</strong> Bump slot height from <code>2.70 &rarr; 2.85 mm</code> and add a 45° flared entry chamfer on every nut mouth.</li>
          <li><strong>Baked-in `.3mf` Support Blockers:</strong> Automatically inject Bambu Studio support-blocker volumes over every nut slot in <code>build_bambu_3mf.py</code> so tree supports ONLY touch the wide open boss undersides and <strong>never enter a single nut slot</strong>.</li>
        </ul>
      </div>
      <div class="detail-card">
        <h4>Hardware &amp; Printability Impact</h4>
        <ul>
          <li>Keeps standard M3 hex nuts (ready for brass heat-set inserts in Prototype 3 later).</li>
          <li>Zero digging or prying out of tiny blind pockets after printing.</li>
          <li>Applies automatically to all 8 perimeter bosses, barrel-jack lugs, and any center splice bosses.</li>
        </ul>
      </div>
    </div>

    <div class="decision-row">
      <div class="simple-toggle">
        <button type="button" class="toggle-btn" id="btn-5-approve" onclick="pickSimple(5, 'Approved')">&#10003; Approve Fix</button>
        <button type="button" class="toggle-btn" id="btn-5-changes" onclick="pickSimple(5, 'Needs Changes')">&#9998; Request Tweaks</button>
      </div>
      <input class="note-input" id="note-5" type="text" placeholder="Optional note for Issue 5..." oninput="refreshUI()" />
    </div>
  </section>

  <!-- =================================================================== -->
  <!-- ISSUE 6 (COMPLICATED — 3 OPTIONS)                                   -->
  <!-- =================================================================== -->
  <section class="issue" id="issue-6">
    <div class="issue-header">
      <div class="issue-title-wrap">
        <span class="issue-num">6</span>
        <h2>Back-Side USB-C Programming Access (With Open/Close Cover)</h2>
      </div>
      <span class="type-pill complex">Complex Fix &bull; Choose 1 of 3 Options</span>
    </div>

    <div class="problem-box">
      <strong>Prototype 1 Root Cause:</strong> The 63&times;66 mm ESP32 breakout board sits sealed flat behind solid <code>BackCover_Left</code> with no access window — requiring full disassembly just to plug in a USB-C cable or press the <code>BOOT</code>/<code>EN</code> buttons.
      <br/><br/>
      <strong>Shared Prototype 2 Layout Upgrade (Verified 0.0 mm³ Collision):</strong> Rotating the breakout board <strong>90°</strong> on <code>BackCover_Left</code> (centered at <code>X = -34.5, Y = 86.5</code>; <code>7.8 mm</code> clear of the HUB75 plug) points the ESP32's USB-C port straight downward into a wide-open <strong>39 mm straight-in finger &amp; plug runway</strong> (<code>Y = 23..63</code>) — keeping the entire opening &amp; cover 100% on <code>BackCover_Left</code> (never crossing the center split) and letting you plug in any standard straight USB-C cable with zero adapters!
    </div>

    <div class="before-panel">
      <div class="render-wrap" onclick="openLightbox(this)">
        <img src="{imgs['issue6_before.png']}" alt="Issue 6 Prototype 1 Before" />
        <span class="zoom-hint">Click to zoom</span>
      </div>
      <div class="before-meta">
        <h3>Why Prototype 1 Had No USB Access</h3>
        <p>Inside view of Prototype 1 <code>BackCover_Left</code>:</p>
        <ul>
          <li>Breakout PCB mounted horizontally at <code>Y = 33..99</code> with USB-C pointing sideways into the closed cavity.</li>
          <li>Solid back plate only had 3.2 mm convection slots — completely sealing off both USB-C and the <code>BOOT</code> button.</li>
          <li>All 3 options below stay <strong>100% flush</strong> when closed so wall-mounting still sits flat against the wall.</li>
        </ul>
      </div>
    </div>

    <div class="options-grid">
      <!-- Option 6A -->
      <div class="opt-card" data-issue="6" data-value="6A" onclick="pickOption(6, '6A', event)">
        <div class="opt-head">
          <span class="opt-label"><span class="radio-circle"></span>Option 6A</span>
          <span class="rec-badge">Recommended</span>
        </div>
        <div class="opt-subtitle">Flush Snap-Fit Removable Access Hatch</div>
        <div class="render-wrap" onclick="openLightbox(this, event)">
          <img src="{imgs['issue6_optA.png']}" alt="Option 6A Snap-Fit Hatch" />
          <span class="zoom-hint">Zoom</span>
        </div>
        <div class="opt-body">
          <p>A clean <code>30&times;40 mm</code> recessed window right below the ESP32 closed by a flush snap-in cover plug with 2 compliant PLA spring tabs and a small fingernail pry notch at the bottom. Pops completely out of the way in 1 second for wide-open cable &amp; button access.</p>
          <div class="pros-cons">
            <div class="pro"><strong>+ Pros:</strong> Cleanest flush look; widest unobstructed finger access to plug USB-C and reach BOOT/EN; prints flat with zero supports and zero hardware.</div>
            <div class="con"><strong>&minus; Cons:</strong> Cover piece detaches while you program (set it next to the scoreboard; easily re-printable in 10 min if misplaced).</div>
          </div>
          <div class="hw-tag">Hardware: None &bull; 1 small flat-printed snap cover</div>
        </div>
      </div>

      <!-- Option 6B -->
      <div class="opt-card" data-issue="6" data-value="6B" onclick="pickOption(6, '6B', event)">
        <div class="opt-head">
          <span class="opt-label"><span class="radio-circle"></span>Option 6B</span>
        </div>
        <div class="opt-subtitle">Captive Sliding Shutter Door (One-Handed Slide)</div>
        <div class="render-wrap" onclick="openLightbox(this, event)">
          <img src="{imgs['issue6_optB.png']}" alt="Option 6B Captive Sliding Shutter" />
          <span class="zoom-hint">Zoom</span>
        </div>
        <div class="opt-body">
          <p>A slim flush shutter riding inside a stepped T-slot track molded into <code>BackCover_Left</code>, with recessed thumb grip ribs and a closed-position detent. Slide it sideways with one thumb to expose the USB-C port; slide it shut when done.</p>
          <div class="pros-cons">
            <div class="pro"><strong>+ Pros:</strong> Permanently captive (impossible to lose); slick 1-handed tool-free open/close; sits 100% flush for wall mounting.</div>
            <div class="con"><strong>&minus; Cons:</strong> Needs tight <code>~0.25 mm</code> sliding track tolerance; slightly more delicate overhang inside the shallow track channel.</div>
          </div>
          <div class="hw-tag">Hardware: None &bull; 1 small flat-printed shutter plate</div>
        </div>
      </div>

      <!-- Option 6C -->
      <div class="opt-card" data-issue="6" data-value="6C" onclick="pickOption(6, '6C', event)">
        <div class="opt-head">
          <span class="opt-label"><span class="radio-circle"></span>Option 6C</span>
        </div>
        <div class="opt-subtitle">Hinged Flip-Open Service Door + Snap Latch</div>
        <div class="render-wrap" onclick="openLightbox(this, event)">
          <img src="{imgs['issue6_optC.png']}" alt="Option 6C Hinged Service Door" />
          <span class="zoom-hint">Zoom</span>
        </div>
        <div class="opt-body">
          <p>A flush recessed door hinged along one vertical edge with a simple <code>1.75 mm</code> PLA filament pin (snip off your spool!) and held closed on the right edge by a compliant snap-latch + thumb notch. Swings open 100°+ like a battery compartment door.</p>
          <div class="pros-cons">
            <div class="pro"><strong>+ Pros:</strong> Permanently attached (can't lose it); full wide-open access when flipped up; flush exterior for wall mounting; zero metal hardware.</div>
            <div class="con"><strong>&minus; Cons:</strong> Slightly more intricate hinge knuckles; requires threading a short piece of 1.75 mm filament during assembly.</div>
          </div>
          <div class="hw-tag">Hardware: 1&times; 42 mm snip of 1.75 mm PLA filament &bull; 1 small door</div>
        </div>
      </div>
    </div>

    <div class="decision-row">
      <div id="status-6" style="font-size:0.88rem;font-weight:700;color:var(--muted);">No option selected yet</div>
      <input class="note-input" id="note-6" type="text" placeholder="Optional note for Issue 6 (e.g., want a cable pass-through notch when closed?)..." oninput="refreshUI()" />
    </div>
  </section>

  <!-- Summary Preview -->
  <section class="summary-card">
    <h3>Approval Summary Preview (Paste Back Into Chat Once Ready)</h3>
    <p style="margin:0;font-size:0.9rem;color:var(--muted);">As you select options above, this summary updates live. Click <strong>Copy Approval Summary</strong> in the bar below and paste it into chat to generate Prototype 2's STLs, Bambu Studio <code>.3mf</code> plates, and updated assembly guide.</p>
    <pre id="summary-preview"></pre>
  </section>
</main>

<!-- Sticky Bottom Bar -->
<div class="bottom-bar">
  <div class="bottom-inner">
    <div class="chip-row">
      <span class="chip" id="chip-1">#1: &mdash;</span>
      <span class="chip" id="chip-2">#2: &mdash;</span>
      <span class="chip" id="chip-3">#3: &mdash;</span>
      <span class="chip" id="chip-4">#4: &mdash;</span>
      <span class="chip" id="chip-5">#5: &mdash;</span>
      <span class="chip" id="chip-6">#6: &mdash;</span>
    </div>
    <div class="bar-btns">
      <button type="button" class="btn-secondary" onclick="downloadJSON()">Download JSON</button>
      <button type="button" class="btn-primary" id="copy-btn" onclick="copySummary()">Copy Approval Summary</button>
    </div>
  </div>
</div>

<!-- Lightbox -->
<div class="lightbox" id="lightbox" onclick="closeLightbox()">
  <button type="button" class="lightbox-close" onclick="closeLightbox()">Close (Esc)</button>
  <img id="lightbox-img" src="" alt="Zoomed 3D Render" onclick="event.stopPropagation()" />
</div>

<script>
const LABELS = {{
  "1A": "Option 1A — Vertical-Bolt Center Splice Plates (Recommended)",
  "1B": "Option 1B — Relocated Bosses + Slim Horizontal Seam Bolt",
  "1C": "Option 1C — Z-Axis Tapered Bow-Tie Locking Keys (Zero Screws)",
  "4A": "Option 4A — Rear-Notched BackCover + Detent Slide-In Dovetail (Recommended)",
  "4B": "Option 4B — Bottom-Up Snap-On Clip Feet",
  "4C": "Option 4C — Integrated Fold-Out Kickstands in BackCover",
  "6A": "Option 6A — Flush Snap-Fit Removable Access Hatch (Recommended)",
  "6B": "Option 6B — Captive Sliding Shutter Door",
  "6C": "Option 6C — Hinged Flip-Open Service Door (Filament Pin + Snap Latch)"
}};

const ISSUE_TITLES = {{
  1: "Issue 1 (Center Frame Seam)",
  2: "Issue 2 (Power-Jack Corner Nut Slot — Raise Jack +8 mm)",
  3: "Issue 3 (Power-Jack Clamp Countersinks — 3.6 mm + 90° Chamfer)",
  4: "Issue 4 (Stand Legs Without Removing Back)",
  5: "Issue 5 (Nut-Slot Supports — Sequential Bridge + .3mf Support Blockers)",
  6: "Issue 6 (Back-Side USB-C Access — 90° Rotated Breakout + Rear Cover)"
}};

const state = {{ 1: null, 2: null, 3: null, 4: null, 5: null, 6: null }};

function pickOption(issue, val, ev) {{
  if (ev && ev.target && ev.target.closest('.render-wrap')) return;
  state[issue] = val;
  document.querySelectorAll(`.opt-card[data-issue="${{issue}}"]`).forEach(c => {{
    c.classList.toggle('selected', c.dataset.value === val);
  }});
  refreshUI();
}}

function pickSimple(issue, val) {{
  state[issue] = val;
  const bApp = document.getElementById(`btn-${{issue}}-approve`);
  const bChg = document.getElementById(`btn-${{issue}}-changes`);
  bApp.classList.toggle('active-approve', val === 'Approved');
  bChg.classList.toggle('active-changes', val === 'Needs Changes');
  refreshUI();
}}

function selectAllRecommended() {{
  pickOption(1, '1A');
  pickSimple(2, 'Approved');
  pickSimple(3, 'Approved');
  pickOption(4, '4A');
  pickSimple(5, 'Approved');
  pickOption(6, '6A');
}}

function buildSummaryText() {{
  const lines = ["Prototype 2 Enclosure Approvals:"];
  for (let i = 1; i <= 6; i++) {{
    const v = state[i];
    const display = v ? (LABELS[v] || v) : "UNDECIDED";
    const note = (document.getElementById(`note-${{i}}`).value || "").trim();
    lines.push(`- ${{ISSUE_TITLES[i]}}: ${{display}}${{note ? " | Note: " + note : ""}}`);
  }}
  return lines.join("\\n");
}}

function refreshUI() {{
  let done = 0;
  for (let i = 1; i <= 6; i++) {{
    const v = state[i];
    if (v) done++;
    const chip = document.getElementById(`chip-${{i}}`);
    const nav = document.getElementById(`nav-${{i}}`);
    chip.classList.remove('set', 'warn');
    nav.classList.remove('decided', 'needs-edit');
    if (!v) {{
      chip.textContent = `#${{i}}: —`;
    }} else if (v === 'Needs Changes') {{
      chip.textContent = `#${{i}}: Tweaks`;
      chip.classList.add('warn');
      nav.classList.add('needs-edit');
    }} else {{
      chip.textContent = `#${{i}}: ${{v === 'Approved' ? 'OK' : v}}`;
      chip.classList.add('set');
      nav.classList.add('decided');
    }}
    const st = document.getElementById(`status-${{i}}`);
    if (st) {{
      st.textContent = v ? `Selected: ${{LABELS[v]}}` : "No option selected yet";
      st.style.color = v ? "var(--accent-dark)" : "var(--muted)";
    }}
  }}
  const pill = document.getElementById('progress-pill');
  pill.textContent = done === 6 ? "6 / 6 ready!" : `${{done}} / 6 decided`;
  pill.classList.toggle('complete', done === 6);
  document.getElementById('summary-preview').textContent = buildSummaryText();
}}

function copySummary() {{
  const text = buildSummaryText();
  const btn = document.getElementById('copy-btn');
  const finish = () => {{
    const orig = btn.textContent;
    btn.textContent = "Copied to Clipboard!";
    btn.style.background = "#059669";
    setTimeout(() => {{ btn.textContent = orig; btn.style.background = ""; }}, 1800);
  }};
  if (navigator.clipboard && navigator.clipboard.writeText) {{
    navigator.clipboard.writeText(text).then(finish).catch(() => fallbackCopy(text, finish));
  }} else {{
    fallbackCopy(text, finish);
  }}
}}

function fallbackCopy(text, cb) {{
  const ta = document.createElement('textarea');
  ta.value = text;
  document.body.appendChild(ta);
  ta.select();
  document.execCommand('copy');
  document.body.removeChild(ta);
  cb();
}}

function downloadJSON() {{
  const payload = {{}};
  for (let i = 1; i <= 6; i++) {{
    payload[`issue_${{i}}`] = {{
      decision: state[i],
      label: state[i] ? (LABELS[state[i]] || state[i]) : null,
      note: (document.getElementById(`note-${{i}}`).value || "").trim()
    }};
  }}
  const blob = new Blob([JSON.stringify(payload, null, 2)], {{ type: "application/json" }});
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob);
  a.download = "prototype2_enclosure_approvals.json";
  a.click();
}}

function openLightbox(wrap, ev) {{
  if (ev) ev.stopPropagation();
  const img = wrap.querySelector('img');
  if (!img) return;
  document.getElementById('lightbox-img').src = img.src;
  document.getElementById('lightbox').classList.add('open');
}}

function closeLightbox() {{
  document.getElementById('lightbox').classList.remove('open');
}}

document.addEventListener('keydown', e => {{
  if (e.key === 'Escape') closeLightbox();
}});

refreshUI();
</script>
</body>
</html>
"""
    with open(OUT_HTML, "w", encoding="utf-8") as f:
        f.write(doc)
    kb = os.path.getsize(OUT_HTML) / 1024.0
    print(f"Wrote {OUT_HTML} ({kb:.1f} KB, {len(imgs)} embedded PNG renders)")


if __name__ == "__main__":
    build_report()
