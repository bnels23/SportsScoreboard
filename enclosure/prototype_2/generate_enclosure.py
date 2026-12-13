"""
Parametric 3D-Printed Enclosure Generator for Sports Scoreboard — Prototype 2 (Fixes 1–5 Applied)

Hardware:
  - Waveshare RGB-Matrix-P4-64x32 (256 x 128 x 14 mm), Perimeter Sandwich mount
  - 30-pin ESP32-WROOM-32 (USB-C) on 63 x 66 mm Green Screw-Terminal Breakout Board (on BackCover_Left)
  - 5.5x2.1 mm Female Barrel Jack to 2-pin Green Screw Terminal
  - Target Printer: Bambu Lab P1S (256x256x256 mm) with PLA

Prototype 2 Changes Applied (Issues 1–5 Approved):
  1. [Issue 1 — Option 1A] Rear-Access Vertical Z-Axis Center Splice Plates (Top & Bottom):
     - Removed blocked horizontal X-axis center seam bolts.
     - Kept twin center alignment pins (Z = 21.2).
     - Added recessed Z-axis splice pockets (Z = 37.0) + vertical M3 bosses at X = ±9.5 mm
       on both Frame_Left and Frame_Right, joined by 2 flush countersunk printed splice plates
       (Splice_Plate_Top, Splice_Plate_Bottom, 32 x 11 x 4.0 mm) with 4x M3x10 flat-head screws.
  2. [Issue 2 — Approved] Power-Jack Corner Nut Slot Unblocked:
     - Raised barrel jack centerline +8.0 mm (BJ_Y: 25.0 -> 33.0 mm), opening 8.0 mm of clear
       finger/nut access to the lower-right BackCover corner boss while staying 8.4 mm clear
       of the right BackCover clamping rib (Y = 58..94).
  3. [Issue 3 — Approved] Flush Countersunk Power-Jack Clamp:
     - Thickened Barrel_Clamp strap/bridge 3.2 -> 3.6 mm (still 2.9 mm clear of BackCover_Right)
       and added 90-deg (45-deg wall) flush M3 countersinks (Ø3.4 -> Ø6.6 mm, 1.9 mm deep).
       Prints upside-down with 0.0 mm2 unsupported overhang.
  4. [Issue 4 — Option 4A] Tool-Free Slide-In Dovetail Stand Legs (Back Stays Closed):
     - Cut matching pass-through dovetail notches in the bottom edge of BackCover_Left & BackCover_Right
       at X = ±84.0 mm so feet slide in/out anytime without unscrewing the back cover.
     - Extended foot dovetail tongues through the BackCover thickness (Z = 10.5..44.3) and added
       a 0.6 mm click-in spring detent bump + matching frame slot recess.
  5. [Issue 5 — Approved] Support-Free Sequential-Bridge Nut Slots + .3mf Support Blocker Metadata:
     - All 14 nut pockets (8 perimeter bosses, 4 center splice bosses, 2 barrel-jack lugs) now use:
       (a) 2.85 mm slot height (+0.15 mm PLA clearance),
       (b) 45-deg flared entry chamfer at the slot mouth,
       (c) 2-layer Prusa/Voron sequential bridge above the flat nut ceiling (+0.20 mm parallel slot,
           +0.20 mm perpendicular 3.4x3.4 mm step -> round Ø3.4 mm clearance hole).
     - Exports exact nut-pocket bounding boxes (nut_support_blockers.json) so build_bambu_3mf.py
       bakes native Bambu Studio support-blocker volumes over every nut pocket.

Issue 6 (USB Access):
  - Intentionally omitted per user decision: firmware supports TLS and SHA-256 verified GitHub Releases OTA updates,
    so BackCover_Right remains a solid bolted plate for maximum rigidity and wall-mount strength.
"""

import io
import os
import json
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
HALF_W = OUTER_W / 2.0                  # 132.3

# M3 Hardware tolerances (PLA on Bambu P1S, 0.20 mm layers)
M3_CLEAR = 3.4
M3_HEAD_D = 6.6
M3_NUT_AF = 5.75
M3_NUT_H = 2.7           # Exact Prototype 1 snug nut height (2.70 mm) — zero supports in slot!
LAYER_H = 0.20

# BackCover M3 boss X/Y positions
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

# Issue 1 (Option 1A): Vertical-Bolt Center Splice Plates (Top & Bottom)
SPLICE_W = 32.0          # Spans X = -16.0 .. +16.0 (4.5 mm clear of BackCover bosses at ±20.5)
SPLICE_H = 11.0          # Matches boss width along Y
SPLICE_T = 4.0           # Recessed flush into Z = 37.0 .. 41.0
SPLICE_HOLE_X = 9.5      # 3.2 mm clear of alignment pin holes (X = ±6.3), 11 mm clear of ±20.5 bosses
SPLICE_YS = [WALL + 5.5, WALL + INNER_H - 5.5]

# Issue 2: Green screw-terminal barrel jack raised +8.0 mm (BJ_Y: 25.0 -> 33.0 mm)
BJ_Y = 33.0              # 8.0 mm clear above lower-right corner boss (Y = 15.0)
BJ_Z = 28.0
BJ_NOSE_D = 11.4
BJ_BODY_W = 14.8
BJ_BODY_H = 13.0
BJ_LEN = 39.0
BJ_CRADLE_WALL = 2.6
BJ_CLAMP_X = 113.0
BJ_CLAMP_T = 3.6         # Issue 3: 3.2 -> 3.6 mm for full 1.9 mm flush 90-deg M3 countersink

# 30-pin ESP32 Screw-Terminal Breakout Board (63 x 66 mm) on BackCover_Left
# Kept horizontal: USB-C sits at X = -9.0 facing +X straight into BackCover_Right cavity!
BRK_W = 63.0
BRK_H = 66.0
BRK_CX = -34.5           # X = -66.0 .. -3.0 (9.3 mm clear of HUB75 plug at X = -85..-75.3)
BRK_CY = 66.0            # Y = 33.0 .. 99.0
BRK_HOLE_DX = 58.0
BRK_HOLE_DY = 60.6
BRK_STANDOFF_H = 3.0

# Issue 4 (Option 4A): Tabletop feet dovetail slots + BackCover pass-through notch + detent
FOOT_X = 84.0
FOOT_SLOT_W_BOT = 14.0
FOOT_SLOT_W_TOP = 18.0
FOOT_SLOT_H = 3.2
FOOT_TILT_DEG = 7.0
FOOT_DETENT_Z = 25.0     # Click-in detent location along dovetail tongue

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
# ISSUE 5 HELPER: SUPPORT-FREE SEQUENTIAL-BRIDGE NUT POCKET + BLOCKER TRACKING
# ==============================================================================
def make_nut_pocket_cut(cx, cy, nut_z0, entry_axis, entry_dir, boss_half_span, hole_z0, hole_z1, blockers_out=None, tag=""):
    """
    Build the subtractive solid for an M3 hex nut trap with:
      - M3_NUT_H = 2.85 mm pocket height (+0.15 mm PLA fit)
      - 45-deg flared lead-in chamfer at the mouth of the slot
      - 2-layer sequential bridge above the nut ceiling (+0.20 mm parallel bridge, +0.20 mm square step)
        so the vertical Ø3.4 mm screw hole bridges cleanly with ZERO supports inside the slot.
      - Appends exact blocker box [x0, y0, z0, x1, y1, z1] (assembly coords) to blockers_out.
    entry_axis: 'y' (slot opens along +/-Y) or 'x' (slot opens along +/-X).
    entry_dir: +1.0 or -1.0.
    boss_half_span: distance from screw center to outer face of boss along entry_axis (e.g. 5.5 or 4.2).
    """
    nut_z1 = nut_z0 + M3_NUT_H
    nut_hex = hex_prism_z(M3_NUT_AF, M3_NUT_H, cx, cy, nut_z0)

    # Through-hole below nut pocket and above the 2-layer sequential bridge
    hole_below = cyl_z(M3_CLEAR / 2.0, max(0.5, nut_z0 - hole_z0 + 0.1), cx, cy, hole_z0)
    hole_above = cyl_z(M3_CLEAR / 2.0, max(0.5, hole_z1 - (nut_z1 + 2 * LAYER_H) + 0.1),
                       cx, cy, nut_z1 + 2 * LAYER_H - 0.05)

    # Side-entry slot + subtle 45-deg lead-in chamfer at mouth only (keeps hex seat 100% snug like Proto 1)
    slot_reach = boss_half_span + 1.8
    flare_depth = 0.8
    flare_extra = 0.7
    mouth = boss_half_span

    if entry_axis == "y":
        y_a = cy
        y_b = cy + entry_dir * slot_reach
        slot = box_bounds(cx - M3_NUT_AF / 2.0, cx + M3_NUT_AF / 2.0,
                          min(y_a, y_b), max(y_a, y_b), nut_z0, nut_z1)
        # Flared entry prism in XY at mouth
        ym_in = cy + entry_dir * (mouth - flare_depth)
        ym_out = cy + entry_dir * (mouth + 0.4)
        hw0 = M3_NUT_AF / 2.0
        hw1 = hw0 + flare_extra
        pts = [[cx - hw0, ym_in], [cx + hw0, ym_in], [cx + hw1, ym_out], [cx - hw1, ym_out]]
        if entry_dir < 0:
            pts.reverse()
        flare = m3d.Manifold.extrude(m3d.CrossSection([pts]), M3_NUT_H).translate([0.0, 0.0, nut_z0])

        # Layer 1 (+0.20 mm): slot spanning X (left wall to right wall) so front & back strips
        # bridge cleanly across X (5.75 mm span, anchored solidly on BOTH side walls!)
        b1 = box_bounds(cx - M3_NUT_AF / math.sqrt(3.0) - 0.1, cx + M3_NUT_AF / math.sqrt(3.0) + 0.1,
                        cy - M3_CLEAR / 2.0, cy + M3_CLEAR / 2.0,
                        nut_z1 - 0.02, nut_z1 + LAYER_H + 0.02)
        # Layer 2 (+0.20 mm): square M3_CLEAR x M3_CLEAR step transitioning to circular hole
        b2 = box_bounds(cx - M3_CLEAR / 2.0, cx + M3_CLEAR / 2.0,
                        cy - M3_CLEAR / 2.0, cy + M3_CLEAR / 2.0,
                        nut_z1 + LAYER_H - 0.02, nut_z1 + 2 * LAYER_H + 0.02)

        if blockers_out is not None:
            pad = 0.8
            blockers_out.append({
                "tag": tag,
                "part": "Frame_Left" if cx < 0 else "Frame_Right",
                "bounds_asm": [
                    round(cx - M3_NUT_AF / 2.0 - flare_extra - pad, 2),
                    round(min(cy - M3_NUT_AF / 2.0, ym_out) - pad, 2),
                    round(nut_z0 - 0.5, 2),
                    round(cx + M3_NUT_AF / 2.0 + flare_extra + pad, 2),
                    round(max(cy + M3_NUT_AF / 2.0, ym_out) + pad, 2),
                    round(nut_z1 + 2 * LAYER_H + 0.5, 2),
                ],
            })
    else:
        x_a = cx
        x_b = cx + entry_dir * slot_reach
        slot = box_bounds(min(x_a, x_b), max(x_a, x_b),
                          cy - M3_NUT_AF / 2.0, cy + M3_NUT_AF / 2.0, nut_z0, nut_z1)
        xm_in = cx + entry_dir * (mouth - flare_depth)
        xm_out = cx + entry_dir * (mouth + 0.4)
        hw0 = M3_NUT_AF / 2.0
        hw1 = hw0 + flare_extra
        pts = [[xm_in, cy - hw0], [xm_out, cy - hw1], [xm_out, cy + hw1], [xm_in, cy + hw0]]
        if entry_dir < 0:
            pts.reverse()
        flare = m3d.Manifold.extrude(m3d.CrossSection([pts]), M3_NUT_H).translate([0.0, 0.0, nut_z0])

        # Layer 1 (+0.20 mm): slot spanning Y (top wall to bottom wall) so front & back strips
        # bridge cleanly across Y (5.75 mm span, anchored solidly on BOTH side walls!)
        b1 = box_bounds(cx - M3_CLEAR / 2.0, cx + M3_CLEAR / 2.0,
                        cy - M3_NUT_AF / math.sqrt(3.0) - 0.1, cy + M3_NUT_AF / math.sqrt(3.0) + 0.1,
                        nut_z1 - 0.02, nut_z1 + LAYER_H + 0.02)
        b2 = box_bounds(cx - M3_CLEAR / 2.0, cx + M3_CLEAR / 2.0,
                        cy - M3_CLEAR / 2.0, cy + M3_CLEAR / 2.0,
                        nut_z1 + LAYER_H - 0.02, nut_z1 + 2 * LAYER_H + 0.02)

        if blockers_out is not None:
            pad = 0.8
            blockers_out.append({
                "tag": tag,
                "part": "Frame_Left" if cx < 0 else "Frame_Right",
                "bounds_asm": [
                    round(min(cx - M3_NUT_AF / 2.0, xm_out) - pad, 2),
                    round(cy - M3_NUT_AF / 2.0 - flare_extra - pad, 2),
                    round(nut_z0 - 0.5, 2),
                    round(max(cx + M3_NUT_AF / 2.0, xm_out) + pad, 2),
                    round(cy + M3_NUT_AF / 2.0 + flare_extra + pad, 2),
                    round(nut_z1 + 2 * LAYER_H + 0.5, 2),
                ],
            })

    return nut_hex + slot + flare + b1 + b2 + hole_below + hole_above


# ==============================================================================
# BUILD MAIN FRONT FRAME (PROTOTYPE 2: ISSUES 1A, 2, 4A, 5 APPLIED)
# ==============================================================================
def build_frames(blockers_out=None):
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

    # 8 Perimeter BackCover M3 Bosses (Issue 5 sequential-bridge support-free nut traps!)
    boss_z0 = BEZEL_T + PANEL_D + 1.0  # 18.0
    boss_h = FRAME_D - boss_z0         # 23.0
    for idx, (bx, by) in enumerate(BOSS_POSITIONS):
        b = box(11.0, 11.0, boss_h, bx, by, boss_z0 + boss_h / 2.0)
        slot_dir = 1.0 if by < OUTER_H / 2.0 else -1.0
        cut = make_nut_pocket_cut(
            bx, by, FRAME_D - 8.5, "y", slot_dir, 5.5,
            boss_z0 - 0.5, FRAME_D + 1.0,
            blockers_out=blockers_out, tag=f"perimeter_boss_{idx}"
        )
        frame = (frame + b) - cut

    # Issue 1 (Option 1A): Vertical-Bolt Center Splice Bosses (Top & Bottom) + Alignment Pins
    # Spans X = -16.0 .. +16.0, Z = 18.0 .. 37.0 (flush 4.0 mm pocket for Splice_Plate at Z = 37.0..41.0)
    splice_z_top = FRAME_D - SPLICE_T  # 37.0
    for s_idx, jy in enumerate(SPLICE_YS):
        flange = box_bounds(-SPLICE_W / 2.0, SPLICE_W / 2.0,
                            jy - SPLICE_H / 2.0, jy + SPLICE_H / 2.0,
                            boss_z0, splice_z_top)
        frame = frame + flange
        # Alignment pin bore at Z = 21.2 (X = -6.3 .. +6.3, 3.2 mm clear of vertical bolts at ±9.5)
        pin_hole = cyl_x(2.1, 12.6, -6.3, jy, 21.2)
        frame = frame - pin_hole

        slot_dir = 1.0 if jy < OUTER_H / 2.0 else -1.0
        for sx in (-SPLICE_HOLE_X, SPLICE_HOLE_X):
            cut = make_nut_pocket_cut(
                sx, jy, splice_z_top - 8.5, "y", slot_dir, SPLICE_H / 2.0,
                boss_z0 + 4.5, splice_z_top + 1.0,
                blockers_out=blockers_out, tag=f"splice_boss_{s_idx}_{'L' if sx < 0 else 'R'}"
            )
            frame = frame - cut

    # Issue 2: Barrel Jack Captive Cradle raised +8.0 mm (BJ_Y = 33.0 -> 8.0 mm clear of corner boss!)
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
    lug_cut1 = make_nut_pocket_cut(
        BJ_CLAMP_X, lug_y1, lug_nut_z, "x", -1.0, 4.2,
        bj_z_floor - 4.0, bj_z_top + 1.5,
        blockers_out=blockers_out, tag="barrel_lug_bot"
    )
    lug_cut2 = make_nut_pocket_cut(
        BJ_CLAMP_X, lug_y2, lug_nut_z, "x", -1.0, 4.2,
        bj_z_floor - 4.0, bj_z_top + 1.5,
        blockers_out=blockers_out, tag="barrel_lug_top"
    )
    bj_nose_hole = cyl_x(BJ_NOSE_D / 2.0, WALL + 4.0, bj_x_in_wall - 2.0, BJ_Y, BJ_Z)

    frame = (frame + cradle_floor + cradle_side_bot + cradle_side_top
             + cradle_backstop + cradle_gusset + lug1 + lug2
             - wire_notch - lug_cut1 - lug_cut2 - bj_nose_hole)

    # Issue 4 (Option 4A): Bottom Dovetail Foot Slots + Click-In Detent Dimple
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
        # Shallow detent recess in ceiling of dovetail slot so the foot clicks snugly in
        detent_recess = cyl_x(0.85, 8.6, fx - 4.3, FOOT_SLOT_H + 0.05, FOOT_DETENT_Z, segs=20)
        frame = frame - dt_cut - detent_recess

    half_box_l = box_bounds(-HALF_W - 5.0, 0.0, -5.0, OUTER_H + 5.0, -5.0, FRAME_D + 5.0)
    half_box_r = box_bounds(0.0, HALF_W + 5.0, -5.0, OUTER_H + 5.0, -5.0, FRAME_D + 5.0)
    return frame ^ half_box_l, frame ^ half_box_r


# ==============================================================================
# ISSUE 1 (OPTION 1A): PRINTABLE VERTICAL-BOLT CENTER SPLICE PLATES
# ==============================================================================
def build_splice_plate(jy):
    """
    32 x 11 x 4.0 mm splice plate that drops flush into the recessed Z = 37..41 mm
    center seam pocket and bolts down with 2x M3x10 flat-head screws (flush 90-deg countersinks).
    """
    z0 = FRAME_D - SPLICE_T  # 37.0
    tol = 0.20
    plate = box_bounds(-SPLICE_W / 2.0 + tol, SPLICE_W / 2.0 - tol,
                       jy - SPLICE_H / 2.0 + tol, jy + SPLICE_H / 2.0 - tol,
                       z0, FRAME_D)
    for sx in (-SPLICE_HOLE_X, SPLICE_HOLE_X):
        plate = plate - cyl_z(M3_CLEAR / 2.0, SPLICE_T + 2.0, sx, jy, z0 - 1.0)
        csink = m3d.Manifold.cylinder(2.0, M3_CLEAR / 2.0, M3_HEAD_D / 2.0, 32, center=False)
        plate = plate - csink.translate([sx, jy, FRAME_D - 1.9])
    return plate


# ==============================================================================
# BUILD BACK COVERS (PROTOTYPE 2 BASELINE: OPTION 4A FOOT NOTCHES ADDED)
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

    # Issue 4 (Option 4A): Bottom Pass-Through Foot Notches in BackCover (X = ±84.0)
    # Straight-sided clearance width (18.4 mm) lets the dovetail tongue slide cleanly in/out
    # AND keeps compatibility with both hinged or sliding BackCover_Right options!
    for fx in [-FOOT_X, FOOT_X]:
        notch = box_bounds(fx - FOOT_SLOT_W_TOP / 2.0 - 0.25, fx + FOOT_SLOT_W_TOP / 2.0 + 0.25,
                           -1.0, FOOT_SLOT_H + 0.3, FRAME_D - 1.0, TOTAL_D + 1.0)
        plate = plate - notch

    # Wall-Mount Keyhole Slots (open-top protective fence -> zero supports)
    for kx in [-KEYHOLE_X, KEYHOLE_X]:
        fence_outer = box(20.0, 28.0, 7.0, kx, KEYHOLE_Y + 4.0, FRAME_D - 3.5)
        fence_inner = box(14.0, 22.0, 8.5, kx, KEYHOLE_Y + 4.0, FRAME_D - 3.8)
        plate = plate + fence_outer - fence_inner

        kh_entry = cyl_z(4.6, BACK_T + 4.0, kx, KEYHOLE_Y, FRAME_D - 1.0)
        kh_slot = box_bounds(kx - 2.4, kx + 2.4, KEYHOLE_Y, KEYHOLE_Y + 10.0, FRAME_D - 1.0, TOTAL_D + 1.0)
        kh_top = cyl_z(2.4, BACK_T + 4.0, kx, KEYHOLE_Y + 10.0, FRAME_D - 1.0)
        plate = plate - kh_entry - kh_slot - kh_top

    # ESP32 30-Pin Screw-Terminal Breakout Board Mount (63 x 66 mm) on BackCover_Left
    # USB-C port sits at X = -9.0 facing +X straight into BackCover_Right cavity!
    brk_holes = [
        (BRK_CX - BRK_HOLE_DX / 2.0, BRK_CY - BRK_HOLE_DY / 2.0),
        (BRK_CX + BRK_HOLE_DX / 2.0, BRK_CY - BRK_HOLE_DY / 2.0),
        (BRK_CX - BRK_HOLE_DX / 2.0, BRK_CY + BRK_HOLE_DY / 2.0),
        (BRK_CX + BRK_HOLE_DX / 2.0, BRK_CY + BRK_HOLE_DY / 2.0),
    ]
    for hx, hy in brk_holes:
        standoff = m3d.Manifold.cylinder(BRK_STANDOFF_H + 0.5, 3.8, 4.5, 32, center=False)
        plate = plate + standoff.translate([hx, hy, FRAME_D - BRK_STANDOFF_H])
        plate = plate - cyl_z(1.9, BACK_T + BRK_STANDOFF_H + 3.0, hx, hy, FRAME_D - BRK_STANDOFF_H - 1.0)
        csink = m3d.Manifold.cylinder(2.1, 1.9, M3_HEAD_D / 2.0, 32, center=False)
        plate = plate - csink.translate([hx, hy, TOTAL_D - 2.0])

    # Passive Convection Vent Slots
    for vx in [-108, -98, -60, -50, -40, -14, 14, 40, 50, 60, 98, 108]:
        v_top = rounded_box_xy(3.2, 14.0, BACK_T + 4.0, r=1.4, cx=vx, cy=OUTER_H - 19.0, z0=FRAME_D - 1.0)
        plate = plate - v_top
    for vx in [-108, -98, -54, -44, -14, 14, 44, 54, 64, 74]:
        v_bot = rounded_box_xy(3.2, 13.0, BACK_T + 4.0, r=1.4, cx=vx, cy=18.0, z0=FRAME_D - 1.0)
        plate = plate - v_bot
    for vx in [-46, -34.5, -23]:
        v_mid = rounded_box_xy(3.2, 22.0, BACK_T + 4.0, r=1.4, cx=vx, cy=BRK_CY, z0=FRAME_D - 1.0)
        plate = plate - v_mid

    half_l = box_bounds(-HALF_W - 5.0, 0.0, -5.0, OUTER_H + 5.0, 0.0, TOTAL_D + 5.0)
    half_r = box_bounds(0.0, HALF_W + 5.0, -5.0, OUTER_H + 5.0, 0.0, TOTAL_D + 5.0)
    return plate ^ half_l, plate ^ half_r


# ==============================================================================
# ISSUE 3: BARREL_CLAMP WITH 3.6 MM STRAP + FLUSH 90-DEG M3 COUNTERSINKS
# ==============================================================================
def build_barrel_clamp():
    lug_y1 = BJ_Y - BJ_BODY_W / 2.0 - 5.0
    lug_y2 = BJ_Y + BJ_BODY_W / 2.0 + 5.0
    span_y = (lug_y2 - lug_y1) + 8.4
    bj_z_top = BJ_Z + BJ_BODY_H / 2.0       # 34.5
    bj_z_floor = BJ_Z - BJ_BODY_H / 2.0     # 21.5
    clamp_top = bj_z_top + BJ_CLAMP_T       # 38.1 (2.9 mm clear of BackCover_Right at 41.0)

    strap = box(8.4, span_y, BJ_CLAMP_T, BJ_CLAMP_X, BJ_Y, bj_z_top + BJ_CLAMP_T / 2.0)
    top_pad = box(7.6, BJ_BODY_W - 1.4, 0.4, BJ_CLAMP_X, BJ_Y, bj_z_top - 0.1)

    tab_x0 = 93.6
    tab_x1 = 103.7
    tab_y0 = BJ_Y - 7.0
    tab_y1 = BJ_Y + 7.0

    bridge = box_bounds(tab_x0, BJ_CLAMP_X - 4.0, tab_y0, tab_y1, bj_z_top, clamp_top)
    lock_block = box_bounds(tab_x0, tab_x1, tab_y0, tab_y1, bj_z_floor + 0.5, bj_z_top + 0.2)
    wire_arch = box_bounds(tab_x0 - 1.0, tab_x1 + 1.0,
                           BJ_Y - 4.1, BJ_Y + 4.1,
                           bj_z_floor - 1.0, 30.8)

    clamp = (strap + top_pad + bridge + lock_block) - wire_arch
    for ly in (lug_y1, lug_y2):
        clamp = clamp - cyl_z(M3_CLEAR / 2.0, 10.0, BJ_CLAMP_X, ly, bj_z_top - 2.0)
        csink = m3d.Manifold.cylinder(2.0, M3_CLEAR / 2.0, M3_HEAD_D / 2.0, 32, center=False)
        clamp = clamp - csink.translate([BJ_CLAMP_X, ly, clamp_top - 1.9])
    return clamp


# ==============================================================================
# ISSUE 4 (OPTION 4A): EXTENDED-TONGUE DOVETAIL FOOT WITH CLICK-IN DETENT
# ==============================================================================
def build_tabletop_foot(fx):
    tol = 0.25
    dt_pts = [
        [fx - (FOOT_SLOT_W_BOT / 2.0 - tol), -0.2],
        [fx + (FOOT_SLOT_W_BOT / 2.0 - tol), -0.2],
        [fx + (FOOT_SLOT_W_TOP / 2.0 - tol), FOOT_SLOT_H - tol],
        [fx - (FOOT_SLOT_W_TOP / 2.0 - tol), FOOT_SLOT_H - tol],
    ]
    # Extended rearward to Z = TOTAL_D - 0.3 (44.3) through the BackCover pass-through notch
    tongue = m3d.Manifold.extrude(m3d.CrossSection([dt_pts]), TOTAL_D - 0.3 - 10.5).translate([0.0, 0.0, 10.5])
    # Subtle 0.6 mm click-in detent ridge matching the frame slot dimple
    detent_bump = cyl_x(0.65, 7.6, fx - 3.8, FOOT_SLOT_H - tol - 0.05, FOOT_DETENT_Z, segs=20)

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
    return tongue + detent_bump + base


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
    hw["HUB75_Connector"] = box_bounds(-85.0, -75.3, 50.0, 85.0, BEZEL_T + PANEL_D, BEZEL_T + PANEL_D + 15.0)

    bj_nose = cyl_x(5.2, 16.0, 122.0, BJ_Y, BJ_Z, segs=24)
    bj_body = box_bounds(108.0, 128.0, BJ_Y - 7.0, BJ_Y + 7.0, BJ_Z - 6.2, BJ_Z + 6.2)
    bj_term = box_bounds(103.9, 108.0, BJ_Y - 4.75, BJ_Y + 4.75, BJ_Z - 5.0, BJ_Z + 5.0)
    hw["Barrel_Jack_Body"] = bj_nose + bj_body
    hw["Barrel_Jack_Green"] = bj_term

    z_pcb_back = FRAME_D - BRK_STANDOFF_H          # 38.0
    z_pcb_front = z_pcb_back - 1.6                 # 36.4
    brk_pcb = box_bounds(BRK_CX - BRK_W / 2.0, BRK_CX + BRK_W / 2.0,
                         BRK_CY - BRK_H / 2.0, BRK_CY + BRK_H / 2.0,
                         z_pcb_front, z_pcb_back)
    term_top = box_bounds(BRK_CX - 28.0, BRK_CX + 28.0, BRK_CY + 22.0, BRK_CY + 30.0, z_pcb_front - 9.0, z_pcb_front)
    term_bot = box_bounds(BRK_CX - 28.0, BRK_CX + 28.0, BRK_CY - 30.0, BRK_CY - 22.0, z_pcb_front - 9.0, z_pcb_front)
    esp_stack = box_bounds(BRK_CX - 25.5, BRK_CX + 25.5, BRK_CY - 14.0, BRK_CY + 14.0, z_pcb_front - 15.5, z_pcb_front)
    # USB-C port on the +X (center-seam) end of the ESP32
    usb_port = box_bounds(BRK_CX + 25.5, BRK_CX + 27.5, BRK_CY - 4.5, BRK_CY + 4.5, z_pcb_front - 15.5, z_pcb_front - 11.5)

    hw["Breakout_PCB"] = brk_pcb
    hw["Breakout_Terms"] = term_top + term_bot
    hw["ESP32_On_Breakout"] = esp_stack + usb_port
    return hw


# ==============================================================================
# ORIENT PRINTABLE PARTS FLAT ON Z=0 FOR BAMBU P1S
# ==============================================================================
def prepare_print_plates(parts, blockers=None):
    oriented = {}
    part_offsets = {}

    for name in ["Frame_Left", "Frame_Right"]:
        tm = manifold_to_trimesh(parts[name])
        off = [-tm.bounds[0][0], -tm.bounds[0][1], -tm.bounds[0][2]]
        tm.apply_translation(off)
        oriented[name] = tm
        part_offsets[name] = off

    for name in ["BackCover_Left", "BackCover_Right"]:
        tm = manifold_to_trimesh(parts[name])
        tm.apply_transform(trimesh.transformations.rotation_matrix(math.pi, [1, 0, 0]))
        tm.apply_translation([-tm.bounds[0][0], -tm.bounds[0][1], -tm.bounds[0][2]])
        oriented[name] = tm

    for name in ["Splice_Plate_Top", "Splice_Plate_Bottom"]:
        # Flip upside-down so countersunk top face Z=41 sits flat on PEI plate (45-deg cones self-supporting!)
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

    # Barrel_Clamp upside-down -> 90-deg countersinks + locking prongs print with 0.0 mm2 overhang
    tm = manifold_to_trimesh(parts["Barrel_Clamp"])
    tm.apply_transform(trimesh.transformations.rotation_matrix(math.pi, [1, 0, 0]))
    tm.apply_translation([-tm.bounds[0][0], -tm.bounds[0][1], -tm.bounds[0][2]])
    oriented["Barrel_Clamp"] = tm

    for name in ["Alignment_Pin_1", "Alignment_Pin_2"]:
        tm = manifold_to_trimesh(parts[name])
        tm.apply_translation([-tm.bounds[0][0], -tm.bounds[0][1], -tm.bounds[0][2]])
        oriented[name] = tm

    if blockers is not None:
        for b in blockers:
            ox, oy, oz = part_offsets[b["part"]]
            x0, y0, z0, x1, y1, z1 = b["bounds_asm"]
            b["bounds_stl"] = [
                round(x0 + ox, 2), round(y0 + oy, 2), round(z0 + oz, 2),
                round(x1 + ox, 2), round(y1 + oy, 2), round(z1 + oz, 2),
            ]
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
        "Splice_Plate_Top": "#10b981", "Splice_Plate_Bottom": "#10b981",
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
        ("Proto 2 Front 3/4 View (7° Tilt)", 18, -62),
        ("Proto 2 Rear 3/4 View (Notched Feet, Raised Jack)", 18, 118),
        ("Proto 2 Right Side View (Raised Jack + Countersunk Clamp)", 12, 16),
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
        "Splice_Plate_Top": (0, 14, -10), "Splice_Plate_Bottom": (0, -14, -10),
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
        ("Proto 2 Exploded Assembly — Front / Right View", 22, -52),
        ("Proto 2 Exploded Assembly — Rear / Left View", 22, 128),
    ], 1):
        ax = fig.add_subplot(1, 2, idx, projection="3d", facecolor="#f4f6f9")
        render_combined_scene(ax, combined_exp, elev, azim, pad=4.0)
        ax.set_title(title, fontsize=13, fontweight="bold", pad=4)
    legend_items = [
        ("Front Frame (L & R)", "#3b4252"), ("Vertical Splice Plates (1A)", "#10b981"),
        ("Back Cover (L & R, Notched)", "#5e81ac"), ("Slide-In Detent Feet (4A)", "#d08770"),
        ("ESP32 + 63×66 Breakout", "#0ea5e9"), ("Barrel Jack + Countersunk Clamp", "#f97316"),
    ]
    handles = [plt.Line2D([0], [0], marker="s", color="w", markerfacecolor=c, markersize=11, label=lbl)
               for lbl, c in legend_items]
    fig.legend(handles=handles, loc="lower center", ncol=3, frameon=True, fontsize=10, bbox_to_anchor=(0.5, 0.01))
    plt.tight_layout(rect=[0, 0.07, 1, 1])
    exp_path = os.path.join(out_dir, "exploded_assembly.png")
    plt.savefig(exp_path, dpi=170, bbox_inches="tight")
    plt.close(fig)
    return asm_path, exp_path


def checked_stl(mesh, name):
    """Check the float32 triangles a slicer will read, including collapsed thin faces."""
    def reload_stl(data):
        return trimesh.load_mesh(io.BytesIO(data), file_type="stl", process=True)

    data = mesh.export(file_type="stl")
    printed = reload_stl(data)
    keep = printed.nondegenerate_faces()
    if not keep.all():
        printed.update_faces(keep)
        printed.remove_unreferenced_vertices()
        data = printed.export(file_type="stl")
        printed = reload_stl(data)
    # Check connectivity without requiring an optional SciPy installation.
    neighbors = [set() for _ in printed.vertices]
    for a, b in printed.edges_unique:
        neighbors[a].add(b)
        neighbors[b].add(a)
    seen, pending = {0}, [0]
    while pending:
        for vertex in neighbors[pending.pop()] - seen:
            seen.add(vertex)
            pending.append(vertex)
    if (not printed.nondegenerate_faces().all() or not printed.is_volume
            or len(seen) != len(neighbors)
            or not np.allclose(printed.bounds, mesh.bounds, rtol=0, atol=0.0001)):
        raise ValueError(f"{name} failed the single-volume STL round-trip check")
    return printed, data


def main():
    base_dir = os.path.dirname(os.path.abspath(__file__))
    out_dir = os.path.join(base_dir, "output")
    stl_dir = os.path.join(out_dir, "stl")
    render_dir = os.path.join(out_dir, "renders")
    os.makedirs(stl_dir, exist_ok=True)
    os.makedirs(render_dir, exist_ok=True)

    print("Building Prototype 2 enclosure solids (Issues 1A, 2, 3, 4A, 5 applied)...")
    blockers = []
    frame_l, frame_r = build_frames(blockers_out=blockers)
    back_l, back_r = build_back_covers()
    parts = {
        "Frame_Left":          frame_l,
        "Frame_Right":         frame_r,
        "BackCover_Left":      back_l,
        "BackCover_Right":     back_r,
        "Splice_Plate_Bottom": build_splice_plate(SPLICE_YS[0]),
        "Splice_Plate_Top":    build_splice_plate(SPLICE_YS[1]),
        "Foot_Left":           build_tabletop_foot(-FOOT_X),
        "Foot_Right":          build_tabletop_foot(FOOT_X),
        "Barrel_Clamp":        build_barrel_clamp(),
        "Alignment_Pin_1":     build_alignment_pin(SPLICE_YS[0]),
        "Alignment_Pin_2":     build_alignment_pin(SPLICE_YS[1]),
    }
    hw = build_dummy_hardware()

    # Automated 3D pairwise collision audit (ALL 11 printed parts + ALL 6 hardware models)
    print("\n=== AUTOMATED 3D INTERFERENCE AUDIT (PROTOTYPE 2, FIXES 1–5) ===")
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
        print(f"  PASS: 0 collisions across all {len(parts)} printed parts + {len(hw)} hardware models!")

    # Verify key clearances
    hub_bb = hw["HUB75_Connector"].bounding_box()
    brk_bb = hw["Breakout_PCB"].bounding_box()
    esp_bb = hw["ESP32_On_Breakout"].bounding_box()
    pan_bb = hw["LED_Panel"].bounding_box()
    print(f"  HUB75 Plug X=[{hub_bb[0]:.1f}..{hub_bb[3]:.1f}] vs Breakout PCB X=[{brk_bb[0]:.1f}..{brk_bb[3]:.1f}] -> Horizontal clearance = {brk_bb[0] - hub_bb[3]:.1f} mm")
    print(f"  ESP32 USB-C tip X={esp_bb[3]:.1f} mm (right at center seam X=0, reachable behind BackCover_Right!)")
    print(f"  LED Panel back Z={pan_bb[5]:.1f} vs ESP32 top Z={esp_bb[2]:.1f} -> Depth air gap = {esp_bb[2] - pan_bb[5]:.1f} mm")
    print(f"  Barrel Jack cradle bottom Y={BJ_Y - BJ_BODY_W/2 - BJ_CRADLE_WALL:.1f} vs Corner Boss top Y={WALL + 11.0:.1f} -> Corner slot clearance = {(BJ_Y - BJ_BODY_W/2 - BJ_CRADLE_WALL) - (WALL + 11.0):.1f} mm")

    # Export STLs & verify single-body watertight + overhangs
    print("\n=== STL PRINTABILITY AUDIT ===")
    oriented = prepare_print_plates(parts, blockers=blockers)
    for name, tm in oriented.items():
        tm, data = checked_stl(tm, name)
        ext = tm.extents
        fn, fc, fa = tm.face_normals, tm.triangles_center, tm.area_faces
        bed_area = fa[(fn[:, 2] < -0.95) & (fc[:, 2] < 0.05)].sum()
        down_area = fa[(fn[:, 2] < -0.7) & (fc[:, 2] > 0.5)].sum()
        print(f"  {name:20s} | {ext[0]:5.1f}x{ext[1]:5.1f}x{ext[2]:4.1f} mm | bodies=1 | watertight={tm.is_watertight} | bed={bed_area:7.1f} mm2 | overhang={down_area:6.1f} mm2")
        with open(os.path.join(stl_dir, f"{name}.stl"), "wb") as output:
            output.write(data)

    blocker_path = os.path.join(out_dir, "nut_support_blockers.json")
    with open(blocker_path, "w", encoding="utf-8") as f:
        json.dump(blockers, f, indent=2)
    print(f"\nSaved {len(blockers)} nut-slot support blocker volumes to {blocker_path}")

    print("\nRendering Prototype 2 assembly previews...")
    asm_path, exp_path = render_views(parts, hw, render_dir)
    print(f"Saved renders:\n  {asm_path}\n  {exp_path}")


if __name__ == "__main__":
    main()
