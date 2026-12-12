"""Prototype 2 concept renders (issues 1-6). Imports Prototype 1 geometry as the baseline."""
import os
import sys
import math
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "prototype_1"))
sys.path.insert(0, HERE)
import generate_enclosure as ge          # Prototype 1 generator (baseline geometry)
import manifold3d as m3d
from render_engine import render, S, side_by_side, add_banner

REN = os.path.join(HERE, "renders")
os.makedirs(REN, exist_ok=True)

box = ge.box
bb = ge.box_bounds
cyl_z = ge.cyl_z
cyl_x = ge.cyl_x
hexz = ge.hex_prism_z

# palette
C_FL, C_FR = "#475569", "#64748b"
C_BL, C_BR = "#5e81ac", "#7ea0c4"
RED, GREEN, ORANGE = "#ef4444", "#10b981", "#f97316"
STEEL, BRASS = "#cbd5e1", "#f59e0b"
SKY = "#38bdf8"


def clip(m, x0, x1, y0, y1, z0, z1):
    return m ^ bb(x0, x1, y0, y1, z0, z1)


def cyl_y(r, y0, y1, cx=0.0, cz=0.0, segs=32):
    return m3d.Manifold.cylinder(y1 - y0, r, r, segs, center=False).rotate([-90, 0, 0]).translate([cx, y0, cz])


def cyl_xx(r, x0, x1, cy=0.0, cz=0.0, segs=32):
    return m3d.Manifold.cylinder(abs(x1 - x0), r, r, segs, center=False).rotate([0, 90, 0]).translate([min(x0, x1), cy, cz])


def hexx(af, x0, x1, cy, cz):
    r = af / math.sqrt(3.0)
    return m3d.Manifold.cylinder(abs(x1 - x0), r, r, 6, center=False).rotate([0, 90, 0]).translate([min(x0, x1), cy, cz])


def save(img, name):
    p = os.path.join(REN, name)
    img.save(p, optimize=True)
    print("  wrote", name, img.size)


# ==============================================================================================
# ISSUE 1 - joining the two frame halves
# ==============================================================================================
BY = ge.WALL + 5.5  # 9.5, centre line of the lower bosses / flanges


def seam_halves(boss_x=26.0, hx=8.5, xlim=70.0, hbolt=True, vbolt=False, bowtie=False):
    """Local model of the lower centre seam of both frame halves (frame floor, front lip, bosses, seam flanges)."""
    halves = []
    for sign in (-1, 1):
        x0, x1 = (-xlim, 0.0) if sign < 0 else (0.0, xlim)
        m = bb(x0, x1, 0, 4, 0, 41) + bb(x0, x1, 0, 26, 0, 3)
        bx = sign * boss_x
        boss = bb(bx - 5.5, bx + 5.5, BY - 5.5, BY + 5.5, 18, 41)
        boss = boss - cyl_z(1.7, 30, bx, BY, 17) - hexz(5.75, 2.7, bx, BY, 32.5) - bb(bx - 2.875, bx + 2.875, BY, BY + 8, 32.5, 35.2)
        fl = bb(min(0, sign * hx), max(0, sign * hx), BY - 5.5, BY + 5.5, 18, 35)
        m = m + boss + fl
        if hbolt:
            m = m - cyl_xx(1.7, -hx - 1, hx + 1, BY, 29)
            if sign < 0:
                m = m - cyl_xx(3.1, -hx - 1, -hx + 3.3, BY, 29)
            else:
                m = m - hexx(5.75, hx - 3.3, hx + 1, BY, 29)
        if vbolt:
            vx = sign * 5.0
            m = m - cyl_z(1.7, 30, vx, BY, 18) - hexz(5.75, 2.7, vx, BY, 31.0) - bb(vx - 2.875, vx + 2.875, BY, BY + 8, 31.0, 33.7)
        if bowtie:
            m = m - bowtie_solid(0.25, 0.0)
        halves.append(m)
    return halves


def bowtie_solid(grow=0.0, lift=0.0):
    pts = [(-9 - grow, -4.5 - grow), (0, -2.0 - grow), (9 + grow, -4.5 - grow),
           (9 + grow, 4.5 + grow), (0, 2.0 + grow), (-9 - grow, 4.5 + grow)]
    cs = m3d.CrossSection([[ [p[0], p[1]] for p in pts ]])
    z0, h = 20.0, 15.0
    s = m3d.Manifold.extrude(cs, h + (0.3 if grow else 0.0), scale_top=[0.96, 0.96])
    return s.translate([0, BY, z0 + lift])


CAM1 = (0.28, 1.0, 0.42)


def issue1_before():
    fl, fr = seam_halves()
    cx = (-38, 38, 0, 26, 0, 41)
    hx = 8.5
    # M3x12 + 3 mm head = 15.3 mm, but only a 12 mm gap exists between flange face and boss
    shank = cyl_xx(1.5, -hx - 12.0, -hx, BY, 29)
    head = cyl_xx(2.75, -hx - 15.0, -hx - 12.0, BY, 29)
    # hex key: short leg along X, long leg perpendicular (both through the boss)
    key = cyl_xx(1.25, -hx - 15.0, -hx - 29.0, BY, 29) + cyl_y(1.25, BY, BY + 34, -hx - 29.0, 29)
    specs = [S(clip(fl, *cx), C_FL), S(clip(fr, *cx), C_FR), S(shank, STEEL, 0.3), S(head, RED, 0.3), S(key, RED, 0.4)]
    labels = [((-26, BY + 5.5, 41), "Frame boss blocks the hex key", RED, (-6, 20)),
              ((-hx - 13, BY, 29), "Screw is 15 mm; gap is only 12 mm", "#b91c1c", (22, 26)),
              ((0, BY + 5.5, 35), "Seam flange (17 mm wide)", "#334155", (26, 14))]
    img, ext = render(specs, CAM1, up=(0, 0, 1), labels=labels, max_edge=4.0, width=1100,
                      legend=[(C_FL, "Frame Left"), (C_FR, "Frame Right"), (STEEL, "M3 screw"), (RED, "Hex key (obstructed)")])
    save(add_banner(img, "Issue 1 — Prototype 1: horizontal seam bolt is boxed in by the back-cover bosses", RED), "issue1_before.png")


def issue1_optA():
    fl, fr = seam_halves(hbolt=False, vbolt=True)
    cx = (-38, 38, 0, 26, 0, 41)
    lift = 12.0
    plate_z0 = 35.0
    plate = bb(-17, 17, BY - 5.5, BY + 5.5, plate_z0, plate_z0 + 4.0)
    for sx in (-5.0, 5.0):
        plate = plate - cyl_z(1.7, 6, sx, BY, plate_z0 - 1) - m3d.Manifold.cylinder(2.0, 1.7, 3.4, 28, False).translate([sx, BY, plate_z0 + 2.0])
    plate = plate.translate([0, 0, lift])
    screws = None
    for sx in (-5.0, 5.0):
        s = cyl_z(1.5, 11, sx, BY, plate_z0 + lift - 7) + m3d.Manifold.cylinder(2.0, 1.5, 3.3, 28, False).translate([sx, BY, plate_z0 + lift + 2.0])
        screws = s if screws is None else screws + s
    specs = [S(clip(fl, *cx), C_FL), S(clip(fr, *cx), C_FR), S(plate, ORANGE, 0.2), S(screws, STEEL, 0.3)]
    arrows = [((0, BY + 14, plate_z0 + lift + 4), (0, BY + 14, plate_z0 + 5), GREEN)]
    labels = [((10, BY + 5.5, plate_z0 + lift + 4), "Splice plate (printed, 34×11×4 mm)", "#c2410c", (22, 22)),
              ((-5, BY, plate_z0 + lift + 5), "2× M3×10 drop in from the rear", "#475569", (-24, 24)),
              ((-5, BY + 6, 33.7), "Nut slot opens into free cavity", "#047857", (-34, 8))]
    img, _ = render(specs, CAM1, up=(0, 0, 1), labels=labels, arrows=arrows, max_edge=2.5, width=1100,
                    legend=[(C_FL, "Frame Left"), (C_FR, "Frame Right"), (ORANGE, "New splice plate"), (STEEL, "M3 screws")])
    save(add_banner(img, "Option 1A — Rear splice plate, vertical screws (nothing in the way)", GREEN), "issue1_optA.png")


def issue1_optB():
    fl, fr = seam_halves(boss_x=54.0, hx=5.5, xlim=70.0)
    cx = (-64, 64, 0, 26, 0, 41)
    hx = 5.5
    scr = cyl_xx(1.5, -hx + 3.3, -hx + 3.3 + 12.0, BY, 29) + cyl_xx(2.75, -hx + 0.3, -hx + 3.3, BY, 29)
    key = cyl_xx(1.25, -hx + 0.3, -hx - 14.0, BY, 29) + cyl_y(1.25, BY, BY + 34, -hx - 14.0, 29)
    specs = [S(clip(fl, *cx), C_FL), S(clip(fr, *cx), C_FR), S(scr, STEEL, 0.3), S(key, GREEN, 0.4)]
    labels = [((-54, BY + 5, 41), "Bosses moved out to X = ±54", ORANGE, (-8, 26)),
              ((-hx - 8, BY + 6, 29), "43 mm open corridor — key swings freely", "#047857", (20, 30)),
              ((0, BY + 5.5, 35), "Slim 11 mm seam flange", "#334155", (24, 8))]
    img, _ = render(specs, (0.28, 1.0, 0.42), up=(0, 0, 1), labels=labels, max_edge=3.0, width=1100,
                    legend=[(C_FL, "Frame Left"), (C_FR, "Frame Right"), (STEEL, "M3×12 screw"), (GREEN, "Hex key (fits)")])
    save(add_banner(img, "Option 1B — Bosses relocated outward, slim horizontal seam bolt", GREEN), "issue1_optB.png")


def issue1_optC():
    fl, fr = seam_halves(hbolt=False, bowtie=True)
    cx = (-38, 38, 0, 26, 0, 41)
    key = bowtie_solid(0.0, 23.0)
    arrows = [((0, BY + 12, 61), (0, BY + 12, 48), GREEN)]
    specs = [S(clip(fl, *cx), C_FL), S(clip(fr, *cx), C_FR), S(key, ORANGE, 0.2)]
    labels = [((0, BY, 58), "Bow-tie key (no screws or nuts)", "#c2410c", (-6, 16)),
              ((0, BY, 34), "Matching pocket in both halves", "#334155", (26, -12))]
    img, _ = render(specs, CAM1, up=(0, 0, 1), labels=labels, arrows=arrows, max_edge=2.5, width=1100,
                    legend=[(C_FL, "Frame Left"), (C_FR, "Frame Right"), (ORANGE, "Tapered bow-tie key")])
    save(add_banner(img, "Option 1C — Tapered bow-tie key pulls the seam shut, zero center screws", GREEN), "issue1_optC.png")


# ==============================================================================================
# ISSUE 2 - blocked nut slot at the power-jack corner
# ==============================================================================================
def issue2():
    orig = ge.BJ_Y
    bx, by = ge.INNER_W / 2.0 - 5.5, ge.WALL + 5.5
    win = (84, 134, -1, 50, 0, 33.9)
    zn0 = ge.FRAME_D - 8.5
    outs = []
    for tag, bjy in (("before", 25.0), ("after", 33.0)):
        ge.BJ_Y = bjy
        _, fr = ge.build_frames()
        part = clip(fr, *win)
        nut = hexz(5.75, 2.7, bx, by, zn0)
        slot = bb(bx - 2.875, bx + 2.875, by, by + 8.0, zn0, zn0 + 2.7)
        side_bot = bb(ge.HALF_W - ge.BJ_LEN - 2.6, ge.INNER_W / 2 + 0.5, bjy - 7.4 - 2.6, bjy - 7.4, 21.5, 34.5)
        specs = [S(part, C_FR)]
        labels = []
        arrows = []
        if tag == "before":
            red = clip(slot ^ side_bot, *win)
            specs.append(S(red, RED, 0.5))
            specs.append(S(nut, STEEL, 0.1))
            labels = [((bx, by + 3.5, 33.8), "Nut slot walled off by the jack cradle", RED, (-26, 18)),
                      ((bx, by, 33.8), "Nut can't reach its trap", "#b91c1c", (-30, -14))]
        else:
            specs.append(S(nut, STEEL, 0.1))
            arrows = [((bx, by + 22, 36), (bx, by + 10, 34.5), GREEN)]
            labels = [((bx, by + 6, 33.8), "Slot open: jack moved up 8 mm", GREEN, (-26, 16)),
                      ((bx, by, 33.8), "Nut drops straight in", "#047857", (-30, -14))]
        img, ext = render(specs, (0.2, 1.0, 0.5), up=(0, 0, 1), labels=labels, arrows=arrows, max_edge=4.0, width=900,
                          legend=[(C_FR, "Frame Right (cut at nut level)"), (STEEL, "M3 nut"), (RED if tag == "before" else GREEN, "Blocked slot" if tag == "before" else "Open slot")])
        outs.append(img)
    ge.BJ_Y = orig
    side_by_side(outs[0], outs[1], "BEFORE — jack at Y=25", "AFTER — jack at Y=33", out=os.path.join(REN, "issue2_solution.png"))
    print("  wrote issue2_solution.png")


# ==============================================================================================
# ISSUE 3 - countersunk clamp holes
# ==============================================================================================
def issue3():
    lug_y = ge.BJ_Y - ge.BJ_BODY_W / 2.0 - 5.0
    cx_ = ge.BJ_CLAMP_X
    clamp = ge.build_barrel_clamp()
    top = ge.BJ_Z + ge.BJ_BODY_H / 2.0 + 3.2   # 37.7
    # section through the screw centre of lug 1 (cut at y = lug_y, keep y <= lug_y)
    win = (96, 122, 0, lug_y, 31, 45)
    before = clip(clamp, *win)
    head = cyl_z(3.3, 1.8, cx_, lug_y, top)
    shank = cyl_z(1.5, 6, cx_, lug_y, top - 6)
    s_before = [S(before, "#fb923c"), S(head, RED, 0.3), S(shank, STEEL, 0.2)]
    lb1 = [((cx_ + 3.3, lug_y, top + 1.8), "Head sits proud (+1.8 mm)", RED, (4, 7))]
    i1, ext = render(s_before, (0.35, 1.0, 0.45), up=(0, 0, 1), labels=lb1, max_edge=2.5, width=900,
                     legend=[("#fb923c", "Barrel clamp"), (RED, "Screw head (proud)"), (STEEL, "M3 screw")])
    # after: 3.6 mm strap + 90 deg countersink
    top2 = top + 0.4
    after = clamp + bb(cx_ - 4.2, cx_ + 4.2, lug_y - 4.2, lug_y + 4.2, top, top2)
    for yy in (lug_y, ge.BJ_Y + ge.BJ_BODY_W / 2.0 + 5.0):
        after = after - cyl_z(1.7, 12, cx_, yy, top - 8) - m3d.Manifold.cylinder(1.9 + 0.02, 1.7, 3.62, 40, False).translate([cx_, yy, top2 - 1.9])
    after = clip(after, *win)
    head2 = m3d.Manifold.cylinder(1.9, 1.5, 3.3, 40, False).translate([cx_, lug_y, top2 - 1.9])
    shank_a = cyl_z(1.5, 4.1, cx_, lug_y, top2 - 6.0)
    s_after = [S(after, "#fb923c"), S(head2, GREEN, 0.3), S(shank_a, STEEL, 0.2)]
    lb2 = [((cx_ + 3.0, lug_y, top2), "Flush 90° countersink", GREEN, (4, 7))]
    i2, _ = render(s_after, (0.35, 1.0, 0.45), up=(0, 0, 1), labels=lb2, max_edge=1.2, width=900, extent=ext,
                   legend=[("#fb923c", "Barrel clamp (3.6 mm)"), (GREEN, "Flat screw head (flush)"), (STEEL, "M3 screw")])
    side_by_side(i1, i2, "BEFORE — straight holes", "AFTER — countersunk, flush", out=os.path.join(REN, "issue3_solution.png"))
    print("  wrote issue3_solution.png")


# ==============================================================================================
# ISSUE 5 - supports trapped in nut slots
# ==============================================================================================
def boss_model(p2):
    bx = by = 0.0
    zn0 = 32.5
    h = 2.85 if p2 else 2.7
    m = bb(-5.5, 5.5, -5.5, 5.5, 18, 41)
    m = m - cyl_z(1.7, 30, 0, 0, 17)
    pocket = hexz(5.75, h, 0, 0, zn0) + bb(-2.875, 2.875, 0, 8.0, zn0, zn0 + h)
    m = m - pocket
    if p2:
        # flared entry at the slot mouth (45 deg lead-in) in the boss wall plane
        pts = [(-2.875, 5.5 - 1.1), (2.875, 5.5 - 1.1), (4.0, 5.5 + 0.1), (-4.0, 5.5 + 0.1)]
        flare = m3d.Manifold.extrude(m3d.CrossSection([[list(p) for p in pts]]), h).translate([0, 0, zn0])
        m = m - flare
        # sacrificial bridge layers over the nut pocket
        m = m - bb(-3.3, 3.3, -1.7, 1.7, zn0 + h - 0.01, zn0 + h + 0.2)
        m = m - bb(-1.7, 1.7, -1.7, 1.7, zn0 + h + 0.2 - 0.01, zn0 + h + 0.4)
    return m, pocket, h


def issue5():
    outs = []
    ext = None
    for p2 in (False, True):
        m, pocket, h = boss_model(p2)
        win = (-6, 0.0, -9, 9, 16, 42)  # cut through the boss centre plane x=0
        specs = [S(clip(m, *win), "#64748b")]
        labels = []
        if not p2:
            sup = clip(pocket, *win)
            col = bb(-0.9, 0.0, -0.9, 0.9, 32.5, 35.2)
            specs.append(S(sup, RED, 0.5))
            labels = [((0, 3.5, 33.8), "Tree support fills the nut slot", RED, (-8, 9)),
                      ((0, -0.5, 35.1), "Flat 5.75 mm ceiling needs support", "#b91c1c", (-8, -10))]
            lg = [("#64748b", "Frame boss (cut open)"), (RED, "Support material jammed in slot")]
        else:
            nut = hexz(5.75, 2.7, 0, 0, 32.55)
            specs.append(S(clip(nut, *win), STEEL, 0.4))
            labels = [((0, 3.5, 33.8), "Open slot + 45° lead-in", GREEN, (-8, 9)),
                      ((0, 0, 35.45), "2 bridge layers, no support", "#047857", (-8, -10))]
            lg = [("#64748b", "Frame boss (cut open)"), (STEEL, "M3 nut")]
        img, ext_ = render(specs, (1.0, 0.25, 0.28), up=(0, 0, 1), labels=labels, max_edge=1.5, width=900,
                           extent=ext, legend=lg)
        if ext is None:
            ext = ext_
        outs.append(img)
    side_by_side(outs[0], outs[1], "BEFORE — supports jam the slot", "AFTER — bridged ceiling, clean slot", out=os.path.join(REN, "issue5_solution.png"))
    print("  wrote issue5_solution.png")


if __name__ == "__main__":
    which = sys.argv[1:] or ["1", "2", "3", "5"]
    if "1" in which:
        issue1_before(); issue1_optA(); issue1_optB(); issue1_optC()
    if "2" in which:
        issue2()
    if "3" in which:
        issue3()
    if "5" in which:
        issue5()

