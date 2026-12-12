# Sports Scoreboard Enclosure — Prototype 2 Print, Wiring & Assembly Guide

## 1. What Changed From Prototype 1 → Prototype 2
Prototype 1 is archived in `enclosure/prototype_1/`. Prototype 2 fixes all 5 mechanical assembly pain points while keeping OTA WiFi auto-updates (no external USB cutout needed):

1. **Vertical-Bolt Center Splice Plates (Issue 1 — Option 1A):** Replaced blocked horizontal center-seam bolts with two flush recessed Z-axis splice plates (`Splice_Plate_Top`, `Splice_Plate_Bottom`) bolted straight down from the open back with `4× M3×10` flat-head screws + 2 alignment pins.
2. **Unblocked Power-Jack Corner Nut Slot (Issue 2):** Raised the barrel jack centerline `+8.0 mm` (`BJ_Y: 25.0 → 33.0 mm`), giving `8.0 mm` of clear room above the lower-right corner boss.
3. **Flush Countersunk Power-Jack Clamp (Issue 3):** Thickened `Barrel_Clamp` to `3.6 mm` with `90°` (`45°`-wall) M3 countersinks so `2× M3×10` flat-head screws sit 100% flush (`0.0 mm²` print overhang).
4. **Tool-Free Slide-In Stand Legs (Issue 4 — Option 4A):** Cut bottom pass-through notches in `BackCover_Left` & `BackCover_Right`, extended the dovetail tongues through the back cover, and added a click-in detent so feet slide on/off anytime with the back cover bolted shut.
5. **Zero Supports Inside Nut Slots (Issue 5):** All 14 nut pockets keep Prototype 1's snug `5.75 × 2.70 mm` hex fit with a subtle `45°` mouth lead-in and 2-layer wall-to-wall sequential bridge ceilings — plus **14 native Bambu Studio `support_blocker` modifier volumes** baked directly into the `.3mf` and verified by G-code audit (**0 support extrusions inside any nut pocket**; Plate 1 supports stop cleanly at `Z = 17.8 mm`).

---

## 2. Files Generated
* **Bambu Studio Ready 3MF (Pre-Sliced w/ 14 Support Blockers):** `enclosure/prototype_2/output/SportsScoreboard_Proto2_BambuP1S.3mf`
* **Interactive Step-by-Step Guide:** `enclosure/prototype_2/SportsScoreboard_Assembly_Guide.html`
* **Individual STLs (11 watertight single-body parts):** `enclosure/prototype_2/output/stl/*.stl`
* **Parametric Generator & Slicer Pipeline:** `enclosure/prototype_2/generate_enclosure.py` & `enclosure/prototype_2/build_bambu_3mf.py`

---

## 3. Bambu Lab P1S Print Plates (PLA — Pre-Configured in `.3mf`)
Open `SportsScoreboard_Proto2_BambuP1S.3mf` in Bambu Studio and print all 4 beds directly:

| Bed | Parts | Est. Time | Filament | Per-Part Overrides Baked In |
|---|---|---|---|---|
| **Bed 1 — Frame Left & Hardware** | `Frame_Left`, `Foot_Left`, `Foot_Right`, `Barrel_Clamp`, `Splice_Plate_Top`, `Splice_Plate_Bottom`, `Alignment_Pin_1`, `Alignment_Pin_2` | ~2h 47m | 99.1g PLA | Tree (Auto, build plate only, `0.24 mm` top Z) + **6 nut-slot support blockers** on `Frame_Left`; 4 walls / 25% gyroid on feet, clamp & splice plates; 100% infill pins |
| **Bed 2 — Frame Right** | `Frame_Right` | ~2h 30m | 83.8g PLA | Tree (Auto, build plate only, `0.24 mm` top Z) + **8 nut-slot support blockers** |
| **Bed 3 — Back Cover Left (Breakout)** | `BackCover_Left` | ~1h 28m | 61.2g PLA | Zero supports, outer face flat on PEI plate |
| **Bed 4 — Back Cover Right** | `BackCover_Right` | ~1h 22m | 60.7g PLA | Zero supports, outer face flat on PEI plate |

**Total:** **~8h 08m** across 4 beds, **304.6g PLA** (`0.20 mm` layer height, 3 walls, 15% Gyroid infill, `0.15 mm` elephant-foot compensation).

---

## 4. Hardware List (Standard M3 Screws & Hex Nuts Only)

| Qty | Item | Where It's Used |
|---|---|---|
| **14** | **M3 × 10 mm flat-head (countersunk)** screws | `8×` Back Covers (`L` & `R`), `4×` Vertical Center Splice Plates (`Top` & `Bottom`), `2×` Countersunk `Barrel_Clamp` |
| **4** | **M3 × 12 mm flat-head (countersunk)** screws | Bolts the `63 × 66 mm` ESP32 breakout board onto `BackCover_Left` standoffs |
| **18** | **M3 hex nuts** | `14×` in support-free frame nut pockets (`8` perimeter + `4` splice + `2` barrel lugs) + `4×` on breakout board inside |
| *Optional* | **1N5819 Schottky diode** + **1000 µF 10V/16V cap** | USB backfeed protection + 5V brownout smoothing |

---

## 5. Quick Assembly Sequence
1. **Prep & Join Frame:** Peel off the open underside tree supports (all 14 nut pockets print completely empty), slide **14× M3 hex nuts** into the flared slots, insert `Alignment_Pin_1` & `Alignment_Pin_2`, drop `Splice_Plate_Top` & `Splice_Plate_Bottom` into the rear seam pockets, and drive **4× M3×10 flat-head screws** straight down.
2. **Drop In LED Panel:** Lay the joined frame face-down on a towel and seat the Waveshare P4 64×32 panel (arrow pointing UP).
3. **Wire & Clamp Barrel Jack:** Land 5V (`+`) and GND (`-`) wires for the panel & ESP32 breakout, seat the barrel jack into the raised side hole, drop `Barrel_Clamp` straight over the wires, and tighten **2× M3×10 flat-head screws** flush.
4. **Mount & Wire ESP32 Breakout:** Bolt the `63 × 66 mm` breakout onto `BackCover_Left` with **4× M3×12 flat-head screws + 4× M3 nuts**, screw in the HUB75 leads & power leads, and plug into the panel.
5. **Power Test & Close:** Quick 5V test, unplug power, tuck wires, and fasten `BackCover_Left` & `BackCover_Right` with **8× M3×10 flat-head screws**.
6. **Tabletop or Wall Mount:** Slide `Foot_Left` & `Foot_Right` straight into the rear-notched bottom dovetails until they click into the detent (7° tilt), or pull them right off by hand and hang on two screws spaced **164 mm** apart.
