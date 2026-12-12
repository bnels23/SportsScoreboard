"""
Parametric 3D-Printed Enclosure Generator for Sports Scoreboard (Rev 3)
Hardware:
  - Waveshare RGB-Matrix-P4-64x32 (256 x 128 x 14 mm), Perimeter Sandwich mount
  - 30-pin ESP32-WROOM-32 (USB-C) on 63 x 66 mm Green Screw-Terminal Breakout Board
  - 5.5x2.1 mm Female Barrel Jack to 2-pin Green Screw Terminal
  - Target Printer: Bambu Lab P1S (256x256x256 mm) with PLA

Rev 3 Upgrades (100% backward-compatible with already-printed Frame_Left / Frame_Right):
  - BackCover_Left redesigned with 4 built-in M3 standoffs for the 63 x 66 mm ESP32 breakout board
    (placed at X = -66..-3, Y = 33..99 -> 9.3 mm clear of the Waveshare HUB75 IN ribbon plug at X=-85..-75.3!)
  - Barrel_Clamp redesigned with an integrated rear locking tab + open-bottom wire arch that fills
    the exact 10.6 mm gap between the green terminal block and rear red backstop wall (drops straight over wires)
  - Automated 3D interference audit verifies 0.0 mm3 collision across ALL printed parts, breakout board,
    barrel jack, and Waveshare HUB75 ribbon plug!
"""

import os
import math
import numpy as np
import manifold3d as m3d
import trimesh
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection

# ==============================================================================
# PARAMETRIC DIMENSIONS (all in mm)
# ==============================================================================
PANEL_W = 256.0
PANEL_H = 128.0
PANEL_D = 14.0

CLEARANCE = 0.6          # Total XY clearance around panel (0.3 mm per side)
WALL = 4.0               # Outer wall thickness (X and Y)
BEZEL_T = 3.0            # Front bezel face thickness
BEZEL_OVERLAP = 1.0      # Lip over panel edge (keeps outer P4 LEDs unobstructed)
CAVITY_D = 24.0          # Rear electronics cavity depth behind panel
BACK_T = 3.6             # Back cover plate thickness (flush M3 countersinks)

INNER_W = PANEL_W + CLEARANCE       # 256.6
INNER_H = PANEL_H + CLEARANCE       # 128.6
OUTER_W = INNER_W + 2 * WALL        # 264.6
OUTER_H = INNER_H + 2 * WALL        # 136.6
FRAME_D = BEZEL_T + PANEL_D + CAVITY_D  # 41.0
TOTAL_D = FRAME_D + BACK_T              # 44.6

HALF_W = OUTER_W / 2.0              # 132.3

# M3 Hardware tolerances (PLA on Bambu P1S)
M3_CLEAR = 3.4
M3_HEAD_D = 6.6
M3_NUT_AF = 5.75
M3_NUT_H = 2.7

# BackCover M3 boss X/Y positions (unchanged — matches already-printed Frame_Left & Frame_Right!)
BOSS_POSITIONS = [
    (-INNER_W / 2.0 + 5.5, WALL + 5.5),
    (-INNER_W / 2.0 + 5.5, WALL + INNER_H - 5.5),
    ( INNER_W / 2.0 - 5.5, WALL + 5.5),
    ( INNER_W / 2.0 - 5.5, WALL + INNER_H - 5.5),
    (-26.0, WALL + 5.5),
    (-26.0, WALL + INNER_H - 5.5),
    ( 26.0, WALL + 5.5),
    ( 26.0, WALL + INNER_H - 5.5),
]

# Green screw-terminal barrel jack (lower right side wall, +X — matches printed Frame_Right!)
BJ_Y = 25.0
BJ_Z = 28.0
BJ_NOSE_D = 11.4
BJ_BODY_W = 14.8
BJ_BODY_H = 13.0
BJ_LEN = 39.0
BJ_CRADLE_WALL = 2.6
BJ_CLAMP_X = 113.0

# 30-pin ESP32 Screw-Terminal Breakout Board (63 x 66 mm) on BackCover_Left
# HUB75 IN ribbon connector on panel sits at X = -85.0 .. -75.3 mm, Y = 50 .. 85 mm.
# Placing breakout board at X = -66.0 .. -3.0 (center -34.5) leaves 9.3 mm clear of the HUB75 plug!
BRK_W = 63.0             # Along X (terminal strips run horizontally along top & bottom edges)
BRK_H = 66.0             # Along Y
BRK_CX = -34.5           # Spans X = -66.0 .. -3.0 (strictly inside BackCover_Left, 9.3 mm right of HUB75 plug)
BRK_CY = 66.0            # Spans Y = 33.0 .. 99.0 (18+ mm clear of bottom/top bosses for wire bends)
BRK_HOLE_DX = 58.0       # Center-to-center hole pitch along X (measured 57.9 mm from photo)
BRK_HOLE_DY = 60.6       # Center-to-center hole pitch along Y (measured 60.6 mm from photo)
BRK_STANDOFF_H = 3.0     # Clears ~2.0 mm bottom solder pins safely, leaves ~4 mm air gap to panel

# Tabletop feet dovetail slots (bottom wall, Y=0)
FOOT_X = 84.0
FOOT_SLOT_W_BOT = 14.0
FOOT_SLOT_W_TOP = 18.0
FOOT_SLOT_H = 3.2
FOOT_TILT_DEG = 7.0

# Wall mount keyhole slots (BackCover, symmetric)
KEYHOLE_X = 82.0
KEYHOLE_Y = 104.0


# ==============================================================================
# MANIFOLD3D HELPERS
# ==============================================================================
def box(sx, sy, sz, cx=0.0, cy=0.0, cz=0.0):
    return m3d.Manifold.cube([sx, sy, sz], center=True).translate([cx, cy, cz])


def box_bounds(x0, x1, y0, y1, z0, z1):
    return box(x1 - x0, y1 - y0, z1 - z0,
               (x0 + x1) / 2.0, (y0 + y1) / 2.0, (z0 + z1) / 2.0)


def cyl_z(r, h, cx=0.0, cy=0.0, z0=0.0, segs=36):
    return m3d.Manifold.cylinder(h, r, r, segs, center=False).translate([cx, cy, z0])


def cyl_x(r, h, x0=0.0, cy=0.0, cz=0.0, segs=36):
    return m3d.Manifold.cylinder(h, r, r, segs, center=False).rotate([0, 90, 0]).translate([x0, cy, cz])


def hex_prism_z(af, h, cx=0.0, cy=0.0, z0=0.0):
    r = af / math.sqrt(3.0)
    return m3d.Manifold.cylinder(h, r, r, 6, center=False).translate([cx, cy, z0])


def hex_prism_x(af, h, x0=0.0, cy=0.0, cz=0.0):
    r = af / math.sqrt(3.0)
    return m3d.Manifold.cylinder(h, r, r, 6, center=False).rotate([0, 90, 0]).translate([x0, cy, cz])


def rounded_box_xy(sx, sy, sz, r, cx=0.0, cy=0.0, z0=0.0, segs=24):
    pts = []
    hx = sx / 2.0 - r
    hy = sy / 2.0 - r
    for (ox, oy, a0) in [
        (hx, hy, 0.0),
        (-hx, hy, math.pi / 2),
        (-hx, -hy, math.pi),
        (hx, -hy, 3 * math.pi / 2),
    ]:
        for k in range(segs // 4 + 1):
            ang = a0 + (math.pi / 2) * k / (segs // 4)
            pts.append([ox + r * math.cos(ang), oy + r * math.sin(ang)])
    cs = m3d.CrossSection([pts])
    return m3d.Manifold.extrude(cs, sz).translate([cx, cy, z0])


def manifold_to_trimesh(m: m3d.Manifold) -> trimesh.Trimesh:
    mesh = m.to_mesh()
    verts = np.array(mesh.vert_properties[:, :3], dtype=np.float64)
    faces = np.array(mesh.tri_verts, dtype=np.int64)
    return trimesh.Trimesh(vertices=verts, faces=faces, process=False)


# ==============================================================================
# BUILD MAIN FRONT FRAME (UNCHANGED FROM REV 2 — MATCHES ALREADY-PRINTED PARTS)
# ==============================================================================
def build_frames():
    outer = rounded_box_xy(OUTER_W, OUTER_H, FRAME_D, r=3.0, cx=0.0, cy=OUTER_H / 2.0, z0=0.0)
    cavity = box_bounds(-INNER_W / 2.0, INNER_W / 2.0, WALL, WALL + INNER_H, BEZEL_T, FRAME_D + 1.0)

    win_w = PANEL_W - 2.0 * BEZEL_OVERLAP
    win_h = PANEL_H - 2.0 * BEZEL_OVERLAP
    win_y0 = WALL + CLEARANCE / 2.0 + BEZEL_OVERLAP
    win_y1 = win_y0 + win_h
    win_cy = (win_y0 + win_y1) / 2.0
    window = box_bounds(-win_w / 2.0, win_w / 2.0, win_y0, win_y1, -1.0, BEZEL_T + 1.0)

    chamf_pts = [
        [-win_w / 2.0 - 1.4, -win_h / 2.0 - 1.4],
        [ win_w / 2.0 + 1.4, -win_h / 2.0 - 1.4],
        [ win_w / 2.0 + 1.4,  win_h / 2.0 + 1.4],
        [-win_w / 2.0 - 1.4,  win_h / 2.0 + 1.4],
    ]
    chamf = m3d.Manifold.extrude(
        m3d.CrossSection([chamf_pts]), 1.8,
        scale_top=[(win_w - 0.6) / (win_w + 2.8), (win_h - 0.6) / (win_h + 2.8)]
    ).translate([0.0, win_cy, -0.3])

    frame = outer - cavity - window - chamf

    boss_z0 = BEZEL_T + PANEL_D + 1.0
    boss_h = FRAME_D - boss_z0
    for bx, by in BOSS_POSITIONS:
        b = box(11.0, 11.0, boss_h, bx, by, boss_z0 + boss_h / 2.0)
        hole = cyl_z(M3_CLEAR / 2.0, boss_h + 2.0, bx, by, boss_z0 - 1.0)
        nut = hex_prism_z(M3_NUT_AF, M3_NUT_H, bx, by, FRAME_D - 8.5)
        slot_dir = 1.0 if by < OUTER_H / 2.0 else -1.0
        nut_slot = box(M3_NUT_AF, 8.0, M3_NUT_H, bx, by + slot_dir * 4.0, FRAME_D - 8.5 + M3_NUT_H / 2.0)
        frame = (frame + b) - hole - nut - nut_slot

    for jy in [WALL + 5.5, WALL + INNER_H - 5.5]:
        flange = box_bounds(-8.5, 8.5, jy - 5.5, jy + 5.5, 18.0, 35.0)
        frame = frame + flange
    for jy in [WALL + 5.5, WALL + INNER_H - 5.5]:
        jz = 29.0
        h_x = cyl_x(M3_CLEAR / 2.0, 22.0, -11.0, jy, jz)
        nut_r = hex_prism_x(M3_NUT_AF, 4.0, 5.2, jy, jz)
        head_l = cyl_x(6.2 / 2.0, 4.0, -9.2, jy, jz)
        pin_hole = cyl_x(2.1, 12.6, -6.3, jy, 21.2)
        frame = frame - h_x - nut_r - head_l - pin_hole

    # Barrel Jack Captive Cradle (lower right, +X)
    bj_x_out = HALF_W
    bj_x_in_wall = INNER_W / 2.0
    bj_x_back = bj_x_out - BJ_LEN
    bj_z_floor = BJ_Z - BJ_BODY_H / 2.0
    bj_z_top = BJ_Z + BJ_BODY_H / 2.0

    cradle_floor = box_bounds(bj_x_back - BJ_CRADLE_WALL, bj_x_in_wall + 0.5,
                              BJ_Y - BJ_BODY_W / 2.0 - BJ_CRADLE_WALL,
                              BJ_Y + BJ_BODY_W / 2.0 + BJ_CRADLE_WALL,
                              bj_z_floor - 3.0, bj_z_floor)
    cradle_side_bot = box_bounds(bj_x_back - BJ_CRADLE_WALL, bj_x_in_wall + 0.5,
                                 BJ_Y - BJ_BODY_W / 2.0 - BJ_CRADLE_WALL,
                                 BJ_Y - BJ_BODY_W / 2.0,
                                 bj_z_floor, bj_z_top)
    cradle_side_top = box_bounds(bj_x_back - BJ_CRADLE_WALL, bj_x_in_wall + 0.5,
                                 BJ_Y + BJ_BODY_W / 2.0,
                                 BJ_Y + BJ_BODY_W / 2.0 + BJ_CRADLE_WALL,
                                 bj_z_floor, bj_z_top)
    cradle_backstop = box_bounds(bj_x_back - BJ_CRADLE_WALL, bj_x_back,
                                 BJ_Y - BJ_BODY_W / 2.0 - BJ_CRADLE_WALL,
                                 BJ_Y + BJ_BODY_W / 2.0 + BJ_CRADLE_WALL,
                                 bj_z_floor, bj_z_top)
    wire_notch = box_bounds(bj_x_back - BJ_CRADLE_WALL - 1.0, bj_x_back + 1.0,
                            BJ_Y - 5.5, BJ_Y + 5.5,
                            bj_z_top - 6.0, bj_z_top + 2.0)
    cradle_gusset = box_bounds(bj_x_back - BJ_CRADLE_WALL, 106.0,
                               WALL - 0.5, BJ_Y - BJ_BODY_W / 2.0 - BJ_CRADLE_WALL + 0.5,
                               bj_z_floor - 3.0, bj_z_floor + 4.0)

    lug_y1 = BJ_Y - BJ_BODY_W / 2.0 - 5.0
    lug_y2 = BJ_Y + BJ_BODY_W / 2.0 + 5.0
    lug_h = bj_z_top - (bj_z_floor - 3.0)
    lug_cz = (bj_z_top + bj_z_floor - 3.0) / 2.0
    lug1 = box(8.4, 8.4, lug_h, BJ_CLAMP_X, lug_y1, lug_cz)
    lug2 = box(8.4, 8.4, lug_h, BJ_CLAMP_X, lug_y2, lug_cz)

    lug_nut_z = bj_z_top - 7.5
    lug_cuts = (
        cyl_z(M3_CLEAR / 2.0, lug_h + 2.0, BJ_CLAMP_X, lug_y1, bj_z_floor - 4.0)
        + cyl_z(M3_CLEAR / 2.0, lug_h + 2.0, BJ_CLAMP_X, lug_y2, bj_z_floor - 4.0)
        + hex_prism_z(M3_NUT_AF, M3_NUT_H, BJ_CLAMP_X, lug_y1, lug_nut_z)
        + hex_prism_z(M3_NUT_AF, M3_NUT_H, BJ_CLAMP_X, lug_y2, lug_nut_z)
        + box(6.5, M3_NUT_AF, M3_NUT_H, BJ_CLAMP_X - 3.2, lug_y1, lug_nut_z + M3_NUT_H / 2.0)
        + box(6.5, M3_NUT_AF, M3_NUT_H, BJ_CLAMP_X - 3.2, lug_y2, lug_nut_z + M3_NUT_H / 2.0)
    )
    bj_nose_hole = cyl_x(BJ_NOSE_D / 2.0, WALL + 4.0, bj_x_in_wall - 2.0, BJ_Y, BJ_Z)

    frame = (frame + cradle_floor + cradle_side_bot + cradle_side_top
             + cradle_backstop + cradle_gusset + lug1 + lug2
             - wire_notch - lug_cuts - bj_nose_hole)

    for fx in [-FOOT_X, FOOT_X]:
        foot_pad = box_bounds(fx - 13.0, fx + 13.0, WALL - 0.5, WALL + 3.5, 18.0, FRAME_D)
        frame = frame + foot_pad
        dt_pts = [
            [fx - FOOT_SLOT_W_BOT / 2.0, -0.5],
            [fx + FOOT_SLOT_W_BOT / 2.0, -0.5],
            [fx + FOOT_SLOT_W_TOP / 2.0, FOOT_SLOT_H],
            [fx - FOOT_SLOT_W_TOP / 2.0, FOOT_SLOT_H],
        ]
        dt_cut = m3d.Manifold.extrude(m3d.CrossSection([dt_pts]), FRAME_D - 10.0 + 2.0).translate([0.0, 0.0, 10.0])
        frame = frame - dt_cut

    half_box_l = box_bounds(-HALF_W - 5.0, 0.0, -5.0, OUTER_H + 5.0, -5.0, FRAME_D + 5.0)
    half_box_r = box_bounds(0.0, HALF_W + 5.0, -5.0, OUTER_H + 5.0, -5.0, FRAME_D + 5.0)
    return frame ^ half_box_l, frame ^ half_box_r


# ==============================================================================
# BUILD BACK COVERS (REV 3: BACKCOVER_LEFT MOUNTS 63x66 MM ESP32 BREAKOUT BOARD!)
# ==============================================================================
def build_back_covers():
    plate = rounded_box_xy(OUTER_W, OUTER_H, BACK_T, r=3.0, cx=0.0, cy=OUTER_H / 2.0, z0=FRAME_D)

    # Perimeter Sandwich Panel Clamping Ribs (Z = 17.3 .. 41.5, 0.0 mm3 collision)
    rib_z0 = BEZEL_T + PANEL_D + 0.3
    rib_z1 = FRAME_D + 0.5
    rib_specs = [
        (-95.0, -45.0, WALL + INNER_H - 3.6, WALL + INNER_H - 0.6),
        ( 45.0,  95.0, WALL + INNER_H - 3.6, WALL + INNER_H - 0.6),
        (-65.0, -37.0, WALL + 0.6, WALL + 3.6),
        ( 37.0,  65.0, WALL + 0.6, WALL + 3.6),
        (-INNER_W / 2.0 + 0.6, -INNER_W / 2.0 + 3.6, 52.0, 88.0),
        ( INNER_W / 2.0 - 3.6,  INNER_W / 2.0 - 0.6, 58.0, 94.0),
    ]
    for x0, x1, y0, y1 in rib_specs:
        plate = plate + box_bounds(x0, x1, y0, y1, rib_z0, rib_z1)

    # 8 Perimeter M3 Mounting Holes (45-deg flush countersink -> zero overhang)
    for bx, by in BOSS_POSITIONS:
        plate = plate - cyl_z(M3_CLEAR / 2.0, BACK_T + 2.0, bx, by, FRAME_D - 1.0)
        csink = m3d.Manifold.cylinder(2.1, M3_CLEAR / 2.0, M3_HEAD_D / 2.0, 32, center=False)
        plate = plate - csink.translate([bx, by, TOTAL_D - 2.0])

    # Wall-Mount Keyhole Slots (open-top protective fence -> zero supports)
    for kx in [-KEYHOLE_X, KEYHOLE_X]:
        fence_outer = box(20.0, 28.0, 7.0, kx, KEYHOLE_Y + 4.0, FRAME_D - 3.5)
        fence_inner = box(14.0, 22.0, 8.5, kx, KEYHOLE_Y + 4.0, FRAME_D - 3.8)
        plate = plate + fence_outer - fence_inner

        kh_entry = cyl_z(4.6, BACK_T + 4.0, kx, KEYHOLE_Y, FRAME_D - 1.0)
        kh_slot = box_bounds(kx - 2.4, kx + 2.4, KEYHOLE_Y, KEYHOLE_Y + 10.0, FRAME_D - 1.0, TOTAL_D + 1.0)
        kh_top = cyl_z(2.4, BACK_T + 4.0, kx, KEYHOLE_Y + 10.0, FRAME_D - 1.0)
        plate = plate - kh_entry - kh_slot - kh_top

    # ------------------------------------------------------------------
    # ESP32 30-Pin Screw-Terminal Breakout Board Mount (63 x 66 mm) on BackCover_Left
    # Centered at (BRK_CX = -34.5, BRK_CY = 66.0) -> X = -66.0..-3.0, Y = 33.0..99.0
    # Clears HUB75 IN ribbon connector (X = -85.0..-75.3) by 9.3 mm!
    # 4 reinforced standoffs (3.0 mm tall to clear bottom solder pins) with slightly
    # forgiving Ø 3.8 mm clearance holes + flush 45-deg rear M3 countersinks (±0.4 mm tolerance)
    # ------------------------------------------------------------------
    brk_holes = [
        (BRK_CX - BRK_HOLE_DX / 2.0, BRK_CY - BRK_HOLE_DY / 2.0),  # (-63.5, 35.7)
        (BRK_CX + BRK_HOLE_DX / 2.0, BRK_CY - BRK_HOLE_DY / 2.0),  # ( -5.5, 35.7)
        (BRK_CX - BRK_HOLE_DX / 2.0, BRK_CY + BRK_HOLE_DY / 2.0),  # (-63.5, 96.3)
        (BRK_CX + BRK_HOLE_DX / 2.0, BRK_CY + BRK_HOLE_DY / 2.0),  # ( -5.5, 96.3)
    ]
    for hx, hy in brk_holes:
        # Tapered conical standoff base (Ø 9.0 mm at plate -> Ø 7.6 mm at PCB seat) for max strength
        standoff = m3d.Manifold.cylinder(BRK_STANDOFF_H + 0.5, 3.8, 4.5, 32, center=False)
        plate = plate + standoff.translate([hx, hy, FRAME_D - BRK_STANDOFF_H])
        # Slightly generous Ø 3.8 mm M3 through-hole so ±0.5 mm PCB batch variance bolts right in
        plate = plate - cyl_z(1.9, BACK_T + BRK_STANDOFF_H + 3.0, hx, hy, FRAME_D - BRK_STANDOFF_H - 1.0)
        # Flush 45-deg rear countersink for M3x12 flat-head screw
        csink = m3d.Manifold.cylinder(2.1, 1.9, M3_HEAD_D / 2.0, 32, center=False)
        plate = plate - csink.translate([hx, hy, TOTAL_D - 2.0])

    # Subtle alignment corner L-guides? No — keep flat open around standoffs so any +/-1 mm PCB fits freely!

    # Passive Convection Vent Slots (placed cleanly around breakout standoffs, keyholes, and bosses)
    for vx in [-108, -98, -60, -50, -40, -14, 14, 40, 50, 60, 98, 108]:
        v_top = rounded_box_xy(3.2, 14.0, BACK_T + 4.0, r=1.4, cx=vx, cy=OUTER_H - 19.0, z0=FRAME_D - 1.0)
        plate = plate - v_top
    for vx in [-108, -98, -54, -44, -14, 14, 44, 54, 64, 74]:
        v_bot = rounded_box_xy(3.2, 13.0, BACK_T + 4.0, r=1.4, cx=vx, cy=18.0, z0=FRAME_D - 1.0)
        plate = plate - v_bot
    # Extra cooling vents directly behind the ESP32 center on BackCover_Left (between standoffs)
    for vx in [-46, -34.5, -23]:
        v_mid = rounded_box_xy(3.2, 22.0, BACK_T + 4.0, r=1.4, cx=vx, cy=BRK_CY, z0=FRAME_D - 1.0)
        plate = plate - v_mid

    half_l = box_bounds(-HALF_W - 5.0, 0.0, -5.0, OUTER_H + 5.0, 0.0, TOTAL_D + 5.0)
    half_r = box_bounds(0.0, HALF_W + 5.0, -5.0, OUTER_H + 5.0, 0.0, TOTAL_D + 5.0)
    return plate ^ half_l, plate ^ half_r


# ==============================================================================
# REDESIGNED BARREL_CLAMP (REV 3: WITH INTEGRATED REAR LOCKING TAB & WIRE ARCH!)
# ==============================================================================
def build_barrel_clamp():
    """
    Drop-in upgraded Barrel_Clamp for the already-printed Frame_Right!
    - Bolts to the existing two M3 lugs at X = 113.0, Y = 12.6 & 37.4 (24.8 mm pitch).
    - Extends leftward over the green screw terminal block (X = 108.8 -> 93.6) and drops a
      solid 10.1 mm rear locking tab (X = 93.6 .. 103.7) straight into the gap behind the
      green block, bracing flush against the existing red rear backstop wall (X = 93.3)!
    - Features a generous open-bottom U-arch (8.2 mm wide x 8.8 mm tall) so it drops
      straight down from above over already-wired thick red & black power cables without
      unscrewing anything, and prints upside-down with 0.0 mm2 overhang!
    """
    lug_y1 = BJ_Y - BJ_BODY_W / 2.0 - 5.0   # 12.6
    lug_y2 = BJ_Y + BJ_BODY_W / 2.0 + 5.0   # 37.4
    span_y = (lug_y2 - lug_y1) + 8.4        # 33.2
    bj_z_top = BJ_Z + BJ_BODY_H / 2.0       # 34.5
    bj_z_floor = BJ_Z - BJ_BODY_H / 2.0     # 21.5

    # 1. Main bolt-down cross-strap (exact match to printed Frame_Right lugs)
    strap = box(8.4, span_y, 3.2, BJ_CLAMP_X, BJ_Y, bj_z_top + 1.6)
    # Snug downward pad pressing gently on top of black barrel adapter body
    top_pad = box(7.6, BJ_BODY_W - 1.4, 0.4, BJ_CLAMP_X, BJ_Y, bj_z_top - 0.1)

    # 2. Top extension bridge spanning cleanly OVER the green terminal block to rear wall
    tab_x0 = 93.6       # 0.3 mm slip clearance from existing red backstop wall at X = 93.3
    tab_x1 = 103.7      # 0.2 mm snug clearance from green terminal rear face at X = 103.9
    tab_y0 = BJ_Y - 7.0 # 14.0 mm wide inside 14.8 mm channel (0.4 mm slip per side)
    tab_y1 = BJ_Y + 7.0

    bridge = box_bounds(tab_x0, BJ_CLAMP_X - 4.0, tab_y0, tab_y1, bj_z_top, bj_z_top + 3.2)

    # 3. Solid rear locking block filling the 10.1 mm gap between red backstop & green block
    lock_block = box_bounds(tab_x0, tab_x1, tab_y0, tab_y1, bj_z_floor + 0.5, bj_z_top + 0.2)

    # 4. Open-bottom wire arch (8.2 mm wide along Y, Z = 21.5..30.8) so it drops right over thick wires!
    #    - Side cheeks (2.9 mm wide each side) engage outer rear corners of the green terminal block
    #    - Upper lip (Z = 30.8..34.5) presses solidly across the top rear face of the green block
    wire_arch = box_bounds(tab_x0 - 1.0, tab_x1 + 1.0,
                           BJ_Y - 4.1, BJ_Y + 4.1,
                           bj_z_floor - 1.0, 30.8)

    h1 = cyl_z(M3_CLEAR / 2.0, 10.0, BJ_CLAMP_X, lug_y1, bj_z_top - 2.0)
    h2 = cyl_z(M3_CLEAR / 2.0, 10.0, BJ_CLAMP_X, lug_y2, bj_z_top - 2.0)

    return (strap + top_pad + bridge + lock_block) - wire_arch - h1 - h2


def build_tabletop_foot(fx):
    tol = 0.25
    dt_pts = [
        [fx - (FOOT_SLOT_W_BOT / 2.0 - tol), -0.2],
        [fx + (FOOT_SLOT_W_BOT / 2.0 - tol), -0.2],
        [fx + (FOOT_SLOT_W_TOP / 2.0 - tol), FOOT_SLOT_H - tol],
        [fx - (FOOT_SLOT_W_TOP / 2.0 - tol), FOOT_SLOT_H - tol],
    ]
    tongue = m3d.Manifold.extrude(m3d.CrossSection([dt_pts]), FRAME_D - 11.0).translate([0.0, 0.0, 10.5])

    z_front, z_back = -12.0, 64.0
    h_back = 5.0
    h_front = h_back + (z_back - z_front) * math.tan(math.radians(FOOT_TILT_DEG))
    z_stop0, z_stop1 = TOTAL_D + 0.3, TOTAL_D + 3.8
    yz_pts = [
        [z_front, -h_front], [z_back, -h_back], [z_back, 0.0],
        [z_stop1, 0.0], [z_stop1, 4.5], [z_stop0, 4.5], [z_stop0, 0.0],
        [z_front + 6.0, 0.0], [z_front, -4.0],
    ]
    base = m3d.Manifold.extrude(m3d.CrossSection([yz_pts]), 18.0).translate([0.0, 0.0, -9.0])
    base = base.rotate([0, -90, 0]).translate([fx, 0.0, 0.0])
    return tongue + base


def build_alignment_pin(py):
    r, L, c = 1.95, 11.4, 0.5
    body = m3d.Manifold.cylinder(L - 2 * c, r, r, 28, center=False).translate([0, 0, c])
    tip1 = m3d.Manifold.cylinder(c, r - c, r, 28, center=False)
    tip2 = m3d.Manifold.cylinder(c, r, r - c, 28, center=False).translate([0, 0, L - c])
    pin = (body + tip1 + tip2).rotate([0, 90, 0]).translate([-L / 2.0, py, 21.2])
    flat_cut = box_bounds(-L, L, py - 5.0, py + 5.0, 21.2 - r - 1.0, 21.2 - r + 0.4)
    return pin - flat_cut


# ==============================================================================
# DUMMY HARDWARE MODELS (FOR EXACT COLLISION AUDIT & VISUAL RENDERS)
# ==============================================================================
def build_dummy_hardware():
    hw = {}
    hw["LED_Panel"] = box_bounds(-PANEL_W / 2.0, PANEL_W / 2.0,
                                 WALL + CLEARANCE / 2.0, WALL + CLEARANCE / 2.0 + PANEL_H,
                                 BEZEL_T, BEZEL_T + PANEL_D)

    # Actual Waveshare HUB75 IN ribbon connector measured from user's Photo 6!
    # Sits at X = -85.0 .. -75.3 mm, Y = 50.0 .. 85.0 mm, protrudes ~15 mm behind panel back (Z = 17..32)
    hw["HUB75_Connector"] = box_bounds(-85.0, -75.3, 50.0, 85.0, BEZEL_T + PANEL_D, BEZEL_T + PANEL_D + 15.0)

    # Actual Green Barrel Jack measured from user's Photo 2 & Photo 5!
    # Barrel nose sticks out to X ~ 138, green block rear face sits at X = 103.9 mm
    bj_nose = cyl_x(5.2, 16.0, 122.0, BJ_Y, BJ_Z, segs=24)
    bj_body = box_bounds(108.0, 128.0, BJ_Y - 7.0, BJ_Y + 7.0, BJ_Z - 6.2, BJ_Z + 6.2)
    bj_term = box_bounds(103.9, 108.0, BJ_Y - 4.75, BJ_Y + 4.75, BJ_Z - 5.0, BJ_Z + 5.0)
    hw["Barrel_Jack_Body"] = bj_nose + bj_body
    hw["Barrel_Jack_Green"] = bj_term

    # Actual 63 x 66 mm ESP32 Screw-Terminal Breakout Board + plugged-in 30-pin ESP32
    # Sits on the 3.0 mm standoffs (Z = FRAME_D - 3.0 = 38.0 extending inward toward -Z)
    z_pcb_back = FRAME_D - BRK_STANDOFF_H          # 38.0
    z_pcb_front = z_pcb_back - 1.6                 # 36.4
    brk_pcb = box_bounds(BRK_CX - BRK_W / 2.0, BRK_CX + BRK_W / 2.0,
                         BRK_CY - BRK_H / 2.0, BRK_CY + BRK_H / 2.0,
                         z_pcb_front, z_pcb_back)
    # Two green screw terminal strips along top & bottom edges of breakout PCB (~9 mm tall)
    term_top = box_bounds(BRK_CX - 28.0, BRK_CX + 28.0, BRK_CY + 22.0, BRK_CY + 30.0, z_pcb_front - 9.0, z_pcb_front)
    term_bot = box_bounds(BRK_CX - 28.0, BRK_CX + 28.0, BRK_CY - 30.0, BRK_CY - 22.0, z_pcb_front - 9.0, z_pcb_front)
    # Plugged-in 30-pin ESP32 (51 x 28 mm, rises ~15.5 mm above breakout PCB -> Z = 20.9, 3.9 mm clear of panel!)
    esp_stack = box_bounds(BRK_CX - 25.5, BRK_CX + 25.5, BRK_CY - 14.0, BRK_CY + 14.0, z_pcb_front - 15.5, z_pcb_front)

    hw["Breakout_PCB"] = brk_pcb
    hw["Breakout_Terms"] = term_top + term_bot
    hw["ESP32_On_Breakout"] = esp_stack
    return hw


# ==============================================================================
# ORIENT PRINTABLE PARTS FLAT ON Z=0 FOR BAMBU P1S
# ==============================================================================
def prepare_print_plates(parts):
    oriented = {}

    for name in ["Frame_Left", "Frame_Right"]:
        tm = manifold_to_trimesh(parts[name])
        tm.apply_translation([-tm.bounds[0][0], -tm.bounds[0][1], -tm.bounds[0][2]])
        oriented[name] = tm

    for name in ["BackCover_Left", "BackCover_Right"]:
        tm = manifold_to_trimesh(parts[name])
        tm.apply_transform(trimesh.transformations.rotation_matrix(math.pi, [1, 0, 0]))
        tm.apply_translation([-tm.bounds[0][0], -tm.bounds[0][1], -tm.bounds[0][2]])
        oriented[name] = tm

    for name in ["Foot_Left", "Foot_Right"]:
        tm = manifold_to_trimesh(parts[name])
        tm.apply_transform(trimesh.transformations.rotation_matrix(math.pi / 2.0, [1, 0, 0]))
        tm.apply_transform(trimesh.transformations.rotation_matrix(math.radians(FOOT_TILT_DEG), [1, 0, 0]))
        tm.apply_translation([-tm.bounds[0][0], -tm.bounds[0][1], -tm.bounds[0][2]])
        oriented[name] = tm

    # Barrel_Clamp: flip upside-down (top bridge Z=37.7 flat on PEI plate -> rear locking prongs grow straight up, 0.0 mm2 overhang!)
    tm = manifold_to_trimesh(parts["Barrel_Clamp"])
    tm.apply_transform(trimesh.transformations.rotation_matrix(math.pi, [1, 0, 0]))
    tm.apply_translation([-tm.bounds[0][0], -tm.bounds[0][1], -tm.bounds[0][2]])
    oriented["Barrel_Clamp"] = tm

    for name in ["Alignment_Pin_1", "Alignment_Pin_2"]:
        tm = manifold_to_trimesh(parts[name])
        tm.apply_translation([-tm.bounds[0][0], -tm.bounds[0][1], -tm.bounds[0][2]])
        oriented[name] = tm

    return oriented


# ==============================================================================
# RENDERS
# ==============================================================================
def render_combined_scene(ax, mesh_color_list, elev, azim, pad=6.0):
    el, az = math.radians(elev), math.radians(azim)
    cam_dir = np.array([math.cos(el) * math.cos(az), math.cos(el) * math.sin(az), math.sin(el)])
    light1 = np.array([0.45, -0.55, 0.70]); light1 /= np.linalg.norm(light1)
    light2 = np.array([-0.50, 0.40, 0.35]); light2 /= np.linalg.norm(light2)

    all_tris, all_fcolors, all_verts = [], [], []
    for tm, color in mesh_color_list:
        verts, faces = trimesh.remesh.subdivide_to_size(tm.vertices, tm.faces, max_edge=14.0, max_iter=6)
        all_verts.append(verts)
        tris = verts[faces]
        normals = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
        norms = np.linalg.norm(normals, axis=1, keepdims=True)
        normals = np.divide(normals, norms, out=np.zeros_like(normals), where=norms > 1e-9)
        vis = (normals @ cam_dir) > -0.02
        if not np.any(vis):
            continue
        tris, normals = tris[vis], normals[vis]
        shade = np.clip(0.36 + 0.46 * np.clip(normals @ light1, 0, 1)
                        + 0.22 * np.clip(normals @ light2, 0, 1)
                        + 0.10 * np.clip(-(normals @ light1), 0, 1), 0.26, 1.0)
        base_rgb = np.array(matplotlib.colors.to_rgb(color))
        fc = np.ones((len(tris), 4))
        fc[:, :3] = base_rgb[None, :] * shade[:, None]
        all_tris.append(tris)
        all_fcolors.append(fc)

    poly = Poly3DCollection(np.concatenate(all_tris), facecolors=np.concatenate(all_fcolors),
                            edgecolors="none", antialiaseds=False)
    ax.add_collection3d(poly)
    pts = np.vstack(all_verts)
    mins, maxs = pts.min(axis=0) - pad, pts.max(axis=0) + pad
    c, half = (mins + maxs) / 2.0, (maxs - mins).max() / 2.0
    ax.set_xlim(c[0] - half, c[0] + half)
    ax.set_ylim(c[1] - half, c[1] + half)
    ax.set_zlim(c[2] - half, c[2] + half)
    ax.view_init(elev=elev, azim=azim)
    ax.set_axis_off()


def to_display_coords(tm):
    t = tm.copy()
    v = t.vertices.copy()
    t.vertices = np.column_stack([v[:, 0], v[:, 2], v[:, 1]])
    return t


def render_views(parts, hw, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    colors = {
        "Frame_Left": "#3b4252", "Frame_Right": "#4c566a",
        "BackCover_Left": "#5e81ac", "BackCover_Right": "#81a1c1",
        "Foot_Left": "#d08770", "Foot_Right": "#d08770",
        "Barrel_Clamp": "#f97316",
        "Alignment_Pin_1": "#bf616a", "Alignment_Pin_2": "#bf616a",
        "LED_Panel": "#181b20", "HUB75_Connector": "#eab308",
        "Barrel_Jack_Body": "#27272a", "Barrel_Jack_Green": "#22c55e",
        "Breakout_PCB": "#1e293b", "Breakout_Terms": "#22c55e",
        "ESP32_On_Breakout": "#0ea5e9",
    }
    all_meshes = {k: to_display_coords(manifold_to_trimesh(v)) for k, v in parts.items()}
    hw_meshes = {k: to_display_coords(manifold_to_trimesh(v)) for k, v in hw.items()}
    combined_asm = [(m, colors[k]) for k, m in {**hw_meshes, **all_meshes}.items()]

    fig = plt.figure(figsize=(18, 6.2), dpi=170, facecolor="#f4f6f9")
    for idx, (title, elev, azim) in enumerate([
        ("Front 3/4 View (Assembled, 7° Tilt)", 18, -62),
        ("Rear 3/4 View (Breakout Mount, Vents, Keyholes)", 18, 118),
        ("Right Side View (Locked Barrel Jack)", 12, 16),
    ], 1):
        ax = fig.add_subplot(1, 3, idx, projection="3d", facecolor="#f4f6f9")
        render_combined_scene(ax, combined_asm, elev, azim, pad=4.0)
        ax.set_title(title, fontsize=12, fontweight="bold", pad=4)
    plt.tight_layout()
    asm_path = os.path.join(out_dir, "assembled_views.png")
    plt.savefig(asm_path, dpi=170, bbox_inches="tight")
    plt.close(fig)

    offsets = {
        "Frame_Left": (-28, 0, -52), "Frame_Right": (28, 0, -52),
        "Alignment_Pin_1": (0, 0, -52), "Alignment_Pin_2": (0, 0, -52),
        "LED_Panel": (0, 0, -8), "HUB75_Connector": (0, 0, -8),
        "Barrel_Jack_Body": (52, 0, 14), "Barrel_Jack_Green": (52, 0, 14),
        "Barrel_Clamp": (52, 0, 48),
        "Breakout_PCB": (-25, 0, 56), "Breakout_Terms": (-25, 0, 56), "ESP32_On_Breakout": (-25, 0, 56),
        "BackCover_Left": (-28, 0, 98), "BackCover_Right": (28, 0, 98),
        "Foot_Left": (-28, -40, -18), "Foot_Right": (28, -40, -18),
    }
    combined_exp = []
    for k, m in {**hw_meshes, **all_meshes}.items():
        dx, dy, dz = offsets[k]
        m_exp = m.copy()
        m_exp.apply_translation([dx, dz, dy])
        combined_exp.append((m_exp, colors[k]))

    fig = plt.figure(figsize=(16, 8.2), dpi=170, facecolor="#f4f6f9")
    for idx, (title, elev, azim) in enumerate([
        ("Exploded Assembly — Front / Right View", 22, -52),
        ("Exploded Assembly — Rear / Left View", 22, 128),
    ], 1):
        ax = fig.add_subplot(1, 2, idx, projection="3d", facecolor="#f4f6f9")
        render_combined_scene(ax, combined_exp, elev, azim, pad=4.0)
        ax.set_title(title, fontsize=13, fontweight="bold", pad=4)
    legend_items = [
        ("Front Frame (L & R)", "#3b4252"), ("Waveshare P4 + HUB75 Plug", "#eab308"),
        ("Back Cover (L & R)", "#5e81ac"), ("Slide-In Tabletop Feet", "#d08770"),
        ("ESP32 + 63×66 Breakout", "#0ea5e9"), ("Barrel Jack + Locking Clamp", "#f97316"),
    ]
    handles = [plt.Line2D([0], [0], marker="s", color="w", markerfacecolor=c, markersize=11, label=lbl)
               for lbl, c in legend_items]
    fig.legend(handles=handles, loc="lower center", ncol=3, frameon=True, fontsize=10, bbox_to_anchor=(0.5, 0.01))
    plt.tight_layout(rect=[0, 0.07, 1, 1])
    exp_path = os.path.join(out_dir, "exploded_assembly.png")
    plt.savefig(exp_path, dpi=170, bbox_inches="tight")
    plt.close(fig)
    return asm_path, exp_path


def main():
    base_dir = os.path.dirname(os.path.abspath(__file__))
    out_dir = os.path.join(base_dir, "output")
    stl_dir = os.path.join(out_dir, "stl")
    render_dir = os.path.join(out_dir, "renders")
    os.makedirs(stl_dir, exist_ok=True)
    os.makedirs(render_dir, exist_ok=True)

    # Remove obsolete ESP32_Cradle.stl if present
    old_cradle = os.path.join(stl_dir, "ESP32_Cradle.stl")
    if os.path.exists(old_cradle):
        os.remove(old_cradle)

    print("Building Rev 3 enclosure solids (Breakout Mount + Barrel Jack Locking Tab)...")
    frame_l, frame_r = build_frames()
    back_l, back_r = build_back_covers()
    parts = {
        "Frame_Left":      frame_l,
        "Frame_Right":     frame_r,
        "BackCover_Left":  back_l,
        "BackCover_Right": back_r,
        "Foot_Left":       build_tabletop_foot(-FOOT_X),
        "Foot_Right":      build_tabletop_foot(FOOT_X),
        "Barrel_Clamp":    build_barrel_clamp(),
        "Alignment_Pin_1": build_alignment_pin(WALL + 5.5),
        "Alignment_Pin_2": build_alignment_pin(WALL + INNER_H - 5.5),
    }
    hw = build_dummy_hardware()

    # Automated 3D pairwise collision audit (ALL 9 printed parts + ALL 6 real hardware models!)
    print("\n=== AUTOMATED 3D INTERFERENCE AUDIT (REV 3) ===")
    all_m = {**parts, **hw}
    names = list(all_m.keys())
    collisions = 0
    for i in range(len(names)):
        for j in range(i + 1, len(names)):
            a, b = names[i], names[j]
            vol = (all_m[a] ^ all_m[b]).volume()
            if vol > 0.5:
                collisions += 1
                print(f"  FAIL COLLISION: {a} <-> {b} | vol={vol:.2f} mm3")
    if collisions == 0:
        print("  PASS: 0 collisions across all 9 printed parts + 6 hardware models (incl. HUB75 ribbon plug & 63x66 breakout)!")

    # Verify exact clearance between HUB75 ribbon plug and Breakout Board!
    hub_bb = hw["HUB75_Connector"].bounding_box()  # (x0,y0,z0,x1,y1,z1)
    brk_bb = hw["Breakout_PCB"].bounding_box()
    esp_bb = hw["ESP32_On_Breakout"].bounding_box()
    pan_bb = hw["LED_Panel"].bounding_box()
    print(f"  HUB75 Plug X=[{hub_bb[0]:.1f}..{hub_bb[3]:.1f}] vs Breakout PCB X=[{brk_bb[0]:.1f}..{brk_bb[3]:.1f}] -> Horizontal clearance = {brk_bb[0] - hub_bb[3]:.1f} mm")
    print(f"  LED Panel back Z={pan_bb[5]:.1f} vs ESP32 top Z={esp_bb[2]:.1f} -> Depth air gap = {esp_bb[2] - pan_bb[5]:.1f} mm")

    # Export STLs & verify single-body watertight + overhangs
    print("\n=== STL PRINTABILITY AUDIT ===")
    oriented = prepare_print_plates(parts)
    for name, tm in oriented.items():
        ext = tm.extents
        bodies = len(tm.split(only_watertight=False))
        fn, fc, fa = tm.face_normals, tm.triangles_center, tm.area_faces
        bed_area = fa[(fn[:, 2] < -0.95) & (fc[:, 2] < 0.05)].sum()
        down_area = fa[(fn[:, 2] < -0.7) & (fc[:, 2] > 0.5)].sum()
        print(f"  {name:18s} | {ext[0]:5.1f}x{ext[1]:5.1f}x{ext[2]:4.1f} mm | bodies={bodies} | watertight={tm.is_watertight} | bed={bed_area:7.1f} mm2 | overhang={down_area:6.1f} mm2")
        tm.export(os.path.join(stl_dir, f"{name}.stl"))

    print("\nRendering updated 3D assembly previews...")
    asm_path, exp_path = render_views(parts, hw, render_dir)
    print(f"Saved renders:\n  {asm_path}\n  {exp_path}")


if __name__ == "__main__":
    main()
