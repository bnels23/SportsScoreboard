"""Render 3 new Issue 6 concepts: making BackCover_Right (the non-ESP32 back plate)
easily openable and closable to reach the center ESP32 USB-C port.

Uses the real Prototype 2 enclosure geometry (with approved Fixes 1A, 2, 3, 4A, 5).
"""
import os
import sys
import math
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import generate_enclosure as p2
import manifold3d as m3d
from render_engine import render, S, add_banner

REN = os.path.join(HERE, "renders")
os.makedirs(REN, exist_ok=True)

bb = p2.box_bounds
box = p2.box
cyl_z = p2.cyl_z
cyl_x = p2.cyl_x


def cyl_y(r, y0, y1, cx=0.0, cz=0.0, segs=28):
    return m3d.Manifold.cylinder(y1 - y0, r, r, segs, center=False).rotate([-90, 0, 0]).translate([cx, y0, cz])


# Palette matching earlier renders
C_FL, C_FR = "#3b4252", "#4c566a"
C_BL, C_BR = "#5e81ac", "#7ea0c4"
SALMON = "#d08770"
RED, GREEN, ORANGE = "#ef4444", "#10b981", "#f97316"
STEEL, BRASS = "#cbd5e1", "#f59e0b"
SKY = "#0ea5e9"


def base_scene_parts():
    fl, fr = p2.build_frames()
    bl, br = p2.build_back_covers()
    hw = p2.build_dummy_hardware()
    parts = {
        "fl": fl, "fr": fr, "bl": bl, "br": br,
        "sp_top": p2.build_splice_plate(p2.SPLICE_YS[1]),
        "sp_bot": p2.build_splice_plate(p2.SPLICE_YS[0]),
        "foot_l": p2.build_tabletop_foot(-p2.FOOT_X),
        "foot_r": p2.build_tabletop_foot(p2.FOOT_X),
        "clamp": p2.build_barrel_clamp(),
    }
    return parts, hw


def usb_cable_center():
    """Straight USB-C plug & cable entering the center ESP32 USB-C port (X = -7.0, Y = 66, Z = 23) from +X/+Z."""
    # Plug body seated into X = -7..+15, Y = 60..72, Z = 20..26, cable sweeping out toward +Z
    plug = bb(-7.0, 15.0, p2.BRK_CY - 5.5, p2.BRK_CY + 5.5, 19.5, 25.5)
    # Curved/angled cable exiting the open right cavity cleanly toward rear (+Z)
    seg1 = cyl_x(2.4, 16.0, 15.0, p2.BRK_CY, 22.5, segs=20)
    elbow = m3d.Manifold.sphere(2.5, 18).translate([31.0, p2.BRK_CY, 22.5])
    seg2 = cyl_z(2.4, 38.0, 31.0, p2.BRK_CY, 22.5, segs=20)
    return plug, (seg1 + elbow + seg2)


def static_base_specs(parts, hw, include_foot_r=True):
    specs = [
        S(parts["fl"], C_FL),
        S(parts["fr"], C_FR),
        S(parts["bl"], C_BL),
        S(parts["sp_top"], GREEN, 0.1),
        S(parts["sp_bot"], GREEN, 0.1),
        S(parts["foot_l"], SALMON),
        S(parts["clamp"], ORANGE),
        S(hw["LED_Panel"], "#181b20"),
        S(hw["Barrel_Jack_Body"], "#27272a"),
        S(hw["Barrel_Jack_Green"], "#22c55e"),
        S(hw["Breakout_PCB"], "#1e293b"),
        S(hw["Breakout_Terms"], "#22c55e"),
        S(hw["ESP32_On_Breakout"], SKY),
    ]
    if include_foot_r:
        specs.append(S(parts["foot_r"], SALMON))
    return specs


def save(img, name):
    path = os.path.join(REN, name)
    img.save(path, optimize=True)
    print(f"  wrote {name} {img.size}")


# Rear 3/4 view looking from behind (+Z) slightly to the +X side (where BackCover_Right lives)
# Note: when looking at the back of the case, +X (BackCover_Right) is on the LEFT of the image!
CAM_REAR = (0.42, 0.34, 1.0)


def render_issue6_v2_before(parts, hw):
    """Current state: BackCover_Right (without ESP32 vents) requires unscrewing 4 M3 bolts to reach USB-C."""
    # Pull BackCover_Right out to the right (+X) and slightly rear (+Z) so the center USB-C port is 100% visible!
    shift = [115.0, 0.0, 22.0]
    br_pull = parts["br"].translate(shift)
    # 4 red M3 screws floating out of the 4 BackCover_Right screw holes
    screws = None
    for bx, by in p2.BOSS_POSITIONS:
        if bx > 0:
            s = cyl_z(1.8, 14.0, bx + shift[0], by, p2.FRAME_D + shift[2] - 2.0) + cyl_z(3.4, 2.2, bx + shift[0], by, p2.TOTAL_D + shift[2] + 6.0)
            screws = s if screws is None else screws + s
    plug, cable = usb_cable_center()
    specs = static_base_specs(parts, hw, include_foot_r=True) + [
        S(br_pull, C_BR, 0.2),
        S(screws, RED, 0.5),
        S(plug, STEEL, 0.3),
        S(cable, "#0284c7", 0.3),
    ]
    arrows = [((110, 68, p2.TOTAL_D + 6), (132, 68, p2.TOTAL_D + 16), RED)]
    labels = [
        ((72 + shift[0], 116, p2.TOTAL_D + shift[2]), "BackCover_Right\n(no ESP32 vents)", "#1e3a8a", (-26, 30)),
        ((122.8 + shift[0], 127.1, p2.TOTAL_D + shift[2] + 8), "4× M3 screws block\nquick access", RED, (34, 24)),
        ((6, p2.BRK_CY, 22.5), "ESP32 USB-C port right at center!", "#0369a1", (56, -24)),
        ((-66, 66, p2.TOTAL_D), "BackCover_Left stays bolted\n(ESP32 mounted inside)", "#334155", (-36, 44)),
    ]
    img, _ = render(
        specs, (0.36, 0.26, 1.0), labels=labels, arrows=arrows, max_edge=12.0, width=1240,
        legend=[(C_BL, "BackCover_Left (ESP32)"), (C_BR, "BackCover_Right (service plate)"),
                (RED, "4× screws to remove"), (SKY, "ESP32 + USB-C plug")]
    )
    save(add_banner(img, "Issue 6 — Removing BackCover_Right (non-vented plate) exposes the center USB-C port", RED),
         "issue6_v2_before.png")


def make_quarter_turn_latch(cx, cy, z_face):
    """Visual 3D model of a flush coin/thumb quarter-turn cam latch on the outer face of BackCover_Right."""
    dial = cyl_z(5.2, 1.4, cx, cy, z_face - 1.35, segs=28)
    slot = box(7.6, 1.8, 1.2, cx, cy, z_face - 0.35)
    stem = cyl_z(2.6, 5.0, cx, cy, z_face - 6.0, segs=20)
    cam = box(10.5, 4.4, 2.2, cx - 2.4, cy, z_face - 5.8)
    return (dial - slot) + stem + cam


def render_issue6_v2_optA(parts, hw):
    """Option 6A (Recommended): Top-Hinged Flip-Up Cover + Twin Flush Bottom Quarter-Turn Latches.
    Flips UP 105° while Foot_Right stays installed underneath!"""
    br = parts["br"]
    # Add top hinge knuckles along Y = OUTER_H (136.6), Z = 43.0
    hy, hz = p2.OUTER_H, p2.FRAME_D + 2.0
    knuckles_door = None
    knuckles_frame = None
    for x0, x1 in [(18, 36), (58, 76), (98, 116)]:
        kd = cyl_x(2.4, x1 - x0, x0, hy, hz, segs=20) + bb(x0, x1, hy - 3.0, hy, hz - 1.6, p2.TOTAL_D)
        knuckles_door = kd if knuckles_door is None else knuckles_door + kd
    for x0, x1 in [(6, 17.4), (36.6, 57.4), (76.6, 97.4), (116.6, 128)]:
        kf = cyl_x(2.4, x1 - x0, x0, hy, hz, segs=20) + bb(x0, x1, hy - 3.5, hy, p2.FRAME_D - 2.0, hz + 1.2)
        knuckles_frame = kf if knuckles_frame is None else knuckles_frame + kf
    pin = cyl_x(1.0, 126.0, 4.0, hy, hz, segs=18)

    # Twin bottom flush quarter-turn cam latches at (26, 9.5) and (122.8, 9.5)
    latches = make_quarter_turn_latch(26.0, 9.5, p2.TOTAL_D) + make_quarter_turn_latch(122.8, 9.5, p2.TOTAL_D)

    # Flip UP 130 deg so the open lid, its inside latches, and the top filament hinge are clearly visible!
    def flip_up(m):
        return m.translate([0.0, -hy, -hz]).rotate([-130.0, 0.0, 0.0]).translate([0.0, hy, hz])

    br_open = flip_up(br + knuckles_door)
    latches_open = flip_up(latches)
    plug, cable = usb_cable_center()

    specs = static_base_specs(parts, hw, include_foot_r=True) + [
        S(knuckles_frame, C_FR, 0.2),
        S(br_open, C_BR, 0.2),
        S(latches_open, ORANGE, 0.5),
        S(pin, BRASS, 0.6),
        S(plug, STEEL, 0.3),
        S(cable, "#0284c7", 0.3),
    ]
    arrows = [((72, 48, p2.TOTAL_D + 10), (72, 114, p2.TOTAL_D + 46), GREEN)]
    # Where bottom latches land after -130 deg flip: y_new = hy + (hy-9.5)*(-cos130) = 136.6 + 81.7 = 218.3, z_new = hz + 127.1*sin130 = 140.4
    labels = [
        ((32, hy, hz), "Top 1.75 mm filament hinge\n(carries wall-mount load)", "#b45309", (-86, 16)),
        ((122.8, 218.0, 140.0), "Twin flush quarter-turn locks\n(coin/thumbnail, 0 screws)", "#c2410c", (56, 8)),
        ((10, p2.BRK_CY, 22.5), "Wide-open USB-C + BOOT access", "#0369a1", (62, -16)),
        ((p2.FOOT_X, 0, 44.6), "Opens with Foot_Right still on!", "#047857", (58, -10)),
    ]
    img, _ = render(
        specs, (0.44, 0.22, 1.0), labels=labels, arrows=arrows, max_edge=12.0, width=1240,
        legend=[(C_BR, "Flip-up BackCover_Right"), (BRASS, "Filament hinge pin"),
                (ORANGE, "Flush quarter-turn locks"), (SALMON, "Feet stay attached")]
    )
    save(add_banner(img, "Option 6A (Recommended) — Top-hinged flip-up plate (opens even with stand legs on!)", GREEN),
         "issue6_v2_optA.png")


def render_issue6_v2_optB(parts, hw):
    """Option 6B: Side-Hinged Swing Door + Twin Center Quarter-Turn Cam Locks."""
    br = parts["br"]
    hx, hz = p2.HALF_W, p2.FRAME_D + 2.0
    knuckles_door = None
    knuckles_frame = None
    for y0, y1 in [(20, 40), (60, 80), (100, 120)]:
        kd = cyl_y(2.4, y0, y1, hx, hz, segs=20) + bb(hx - 3.0, hx, y0, y1, hz - 1.6, p2.TOTAL_D)
        knuckles_door = kd if knuckles_door is None else knuckles_door + kd
    for y0, y1 in [(8, 19.4), (40.6, 59.4), (80.6, 99.4), (120.6, 130)]:
        kf = cyl_y(2.4, y0, y1, hx, hz, segs=20) + bb(hx - 3.5, hx, y0, y1, p2.FRAME_D - 2.0, hz + 1.2)
        knuckles_frame = kf if knuckles_frame is None else knuckles_frame + kf
    pin = cyl_y(1.0, 6.0, 131.0, hx, hz, segs=18)

    # Twin center-seam flush quarter-turn cam latches at (26, 9.5) and (26, 127.1)
    latches = make_quarter_turn_latch(26.0, 9.5, p2.TOTAL_D) + make_quarter_turn_latch(26.0, p2.WALL + p2.INNER_H - 5.5, p2.TOTAL_D)

    # Swing open 130 deg so the inside face of the cabinet door & orange cam locks are clearly visible!
    def swing_open(m):
        return m.translate([-hx, 0.0, -hz]).rotate([0.0, 130.0, 0.0]).translate([hx, 0.0, hz])

    br_open = swing_open(br + knuckles_door)
    latches_open = swing_open(latches)
    foot_r_slid = parts["foot_r"].translate([0.0, 0.0, 32.0])
    plug, cable = usb_cable_center()

    specs = static_base_specs(parts, hw, include_foot_r=False) + [
        S(foot_r_slid, SALMON, 0.1),
        S(knuckles_frame, C_FR, 0.2),
        S(br_open, C_BR, 0.2),
        S(latches_open, ORANGE, 0.5),
        S(pin, BRASS, 0.6),
        S(plug, STEEL, 0.3),
        S(cable, "#0284c7", 0.3),
    ]
    arrows = [((35, 66, p2.TOTAL_D + 12), (122, 66, p2.TOTAL_D + 52), GREEN)]
    # Latch at x=26 moves to hx + (hx-26)*(-cos130) = 132.3 + 68.3 = 200.6, z = hz + 106.3*sin130 = 124.4
    labels = [
        ((hx, 110, hz), "Outer-edge filament hinge\n(swings out 130°)", "#b45309", (-32, 42)),
        ((200.6, 127.1, 124.4), "Twin center quarter-turn locks\n(flush for wall mount)", "#c2410c", (42, 26)),
        ((10, p2.BRK_CY, 22.5), "Direct straight-in USB-C access", "#0369a1", (56, -24)),
        ((p2.FOOT_X, -2, 74), "Slide Foot_Right back 1 sec\nto clear bottom notch", "#64748b", (-42, -22)),
    ]
    img, _ = render(
        specs, (0.34, 0.30, 1.0), labels=labels, arrows=arrows, max_edge=12.0, width=1240,
        legend=[(C_BR, "Side-hinged BackCover_Right"), (BRASS, "Filament hinge pin"),
                (ORANGE, "Flush quarter-turn locks"), (SKY, "ESP32 + USB-C plug")]
    )
    save(add_banner(img, "Option 6B — Side-hinged cabinet swing door + center quarter-turn locks", GREEN),
         "issue6_v2_optB.png")


def render_issue6_v2_optC(parts, hw):
    """Option 6C: Hook-and-Slide Bayonet Lift-Off Plate + Edge Thumb Release (Fully Detachable, Zero Hinges)."""
    br = parts["br"]
    # 4 molded bayonet L-hooks on the inner face of BackCover_Right at the 4 boss positions
    hooks = None
    for bx, by in p2.BOSS_POSITIONS:
        if bx > 0:
            stem = bb(bx - 2.8, bx + 2.8, by - 2.6, by + 2.6, p2.FRAME_D - 5.5, p2.FRAME_D + 0.2)
            lip = bb(bx - 8.2, bx + 2.8, by - 2.6, by + 2.6, p2.FRAME_D - 8.0, p2.FRAME_D - 5.2)
            h = stem + lip
            hooks = h if hooks is None else hooks + h
    # Flush thumb-release spring latch on the outer right edge (X = 132.3, Y = 68)
    edge_latch = bb(p2.HALF_W - 6.0, p2.HALF_W + 0.8, 56.0, 80.0, p2.FRAME_D - 2.5, p2.TOTAL_D)

    # Pull plate off to the right and turn it 135 deg so its inside face with all 4 orange L-bayonet hooks faces the viewer!
    px, pz = 66.0, p2.FRAME_D
    def place_off(m):
        return m.translate([-px, 0.0, -pz]).rotate([0.0, 135.0, 0.0]).translate([218.0, 0.0, p2.FRAME_D + 26.0])

    br_off = place_off(br)
    hooks_off = place_off(hooks)
    latch_off = place_off(edge_latch)
    plug, cable = usb_cable_center()

    specs = static_base_specs(parts, hw, include_foot_r=True) + [
        S(br_off, C_BR, 0.2),
        S(hooks_off, ORANGE, 0.5),
        S(latch_off, GREEN, 0.5),
        S(plug, STEEL, 0.3),
        S(cable, "#0284c7", 0.3),
    ]
    arrows = [
        ((106, 68, p2.TOTAL_D + 4), (156, 68, p2.TOTAL_D + 16), GREEN),
    ]
    labels = [
        ((172, 68, p2.FRAME_D - 18), "1. Press edge thumb latch\n2. Slide 6 mm & lift off", "#047857", (-4, -54)),
        ((246, 127, p2.FRAME_D + 54), "4× molded L-bayonet hooks\n(zero screws, zero hinges)", "#c2410c", (-10, 30)),
        ((10, p2.BRK_CY, 22.5), "Plate completely out of the way\nfor USB-C flashing & wiring", "#0369a1", (48, -32)),
    ]
    img, _ = render(
        specs, (0.34, 0.28, 1.0), labels=labels, arrows=arrows, max_edge=12.0, width=1240,
        legend=[(C_BR, "Detachable BackCover_Right"), (ORANGE, "4× bayonet hooks"),
                (GREEN, "Edge thumb latch"), (SKY, "ESP32 + USB-C plug")]
    )
    save(add_banner(img, "Option 6C — Hook-and-slide bayonet lift-off plate (zero hinges, fully removable)", GREEN),
         "issue6_v2_optC.png")


def main():
    parts, hw = base_scene_parts()
    render_issue6_v2_before(parts, hw)
    render_issue6_v2_optA(parts, hw)
    render_issue6_v2_optB(parts, hw)
    render_issue6_v2_optC(parts, hw)


if __name__ == "__main__":
    main()
