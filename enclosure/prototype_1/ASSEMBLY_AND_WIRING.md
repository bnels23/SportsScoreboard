# Sports Scoreboard Enclosure — Print, Wiring & Assembly Guide

## 1. Files Generated
* **Bambu Studio Ready 3MF:** `enclosure/output/SportsScoreboard_BambuP1S.3mf`
* **Individual STLs:** `enclosure/output/stl/*.stl` (10 watertight parts)
* **Parametric Generator:** `enclosure/generate_enclosure.py` (edit any constant at the top and re-run to adjust tolerances)
* **3D Visual Previews:** `enclosure/output/renders/assembled_views.png` & `exploded_assembly.png`

---

## 2. Bambu Lab P1S Print Settings (PLA — Pre-Configured in `.3mf`)
`SportsScoreboard_BambuP1S.3mf` is a native, pre-sliced **4-bed Bambu Studio project** configured for the **Bambu Lab P1S (0.4 mm nozzle, PLA)**. Just open it in Bambu Studio, select any bed, and hit **Print Plate**:

| Bed | Parts | Est. Time | Filament | Per-Part Overrides Baked In |
|---|---|---|---|---|
| **Bed 1 — Frame Left & Hardware** | `Frame_Left`, `Foot_Left`, `Foot_Right`, `ESP32_Cradle`, `Barrel_Clamp`, `Alignment_Pin_1`, `Alignment_Pin_2` | ~2h 57m | 103g PLA | Tree (Auto, build plate only) on `Frame_Left`; 4 walls / 25% gyroid on feet & clamp; 100% infill horizontal alignment pins (no brim needed) |
| **Bed 2 — Frame Right** | `Frame_Right` | ~2h 27m | 82g PLA | Tree (Auto, build plate only) for internal screw bosses & barrel jack cradle |
| **Bed 3 — Back Cover Left** | `BackCover_Left` | ~1h 23m | 60g PLA | Zero supports, outer face flat on PEI plate |
| **Bed 4 — Back Cover Right** | `BackCover_Right` | ~1h 23m | 61g PLA | Zero supports, outer face flat on PEI plate |

**Global Settings Baked Into Project:** `0.20 mm` layer height, `3` wall loops, `5` top / `4` bottom shell layers, `15%` Gyroid infill, `0.15 mm` elephant-foot compensation, aligned seams, **Bambu Lab P1S 0.4 nozzle** + **Bambu PLA Basic** (swap filament preset in 1 click if using Generic PLA).
**Total:** ~**8h 10m** across 4 beds, **~305g PLA**.

---

## 3. Hardware Shopping List (What to Order)
You only need **one single M3 metric screw & nut assortment kit** (~$8 on Amazon) plus basic soldering supplies:

| Qty | Item | Where It's Used |
|---|---|---|
| **8** | **M3 × 10 mm flat-head (countersunk)** screws + **8× M3 hex nuts** | Bolts `BackCover_Left` & `BackCover_Right` flush to the Frame (won't scratch walls) |
| **2** | **M3 × 12 mm** screws + **2× M3 hex nuts** | Bolts `Frame_Left` & `Frame_Right` together across the center seam |
| **2** | **M3 × 10 mm** screws + **2× M3 hex nuts** | Secures `Barrel_Clamp` over the green barrel jack adapter |
| **2** | **M3 × 10 mm flat-head (countersunk)** screws + **2× M3 hex nuts** | Bolts the 15° `ESP32_Cradle` flush to the inside of `BackCover_Left` |
| *Optional* | **1N5819 Schottky diode** (1A) | In series on `5V → ESP32 VIN` to prevent USB backfeed |
| *Optional* | **1000 µF 10V or 16V electrolytic capacitor** | Across `5V` and `GND` at the green screw terminal to prevent brownouts |
| *Optional* | **2× WAGO 221-413** lever nuts (or just land both wire pairs in the green screw terminal) | Clean 5V & GND power split between panel and ESP32 |

*(Total fasteners: 14× M3 screws + 14× M3 hex nuts. Every nut drops into a printed hex trap—no heat-set inserts required!)*

---

## 4. Internal Wiring Diagram

### Power Distribution (5V 4A Supply → Green Screw-Terminal Barrel Jack)
```
5V 4A Wall Adapter (5.5×2.1 mm center-positive)
        │
        ▼
[ Green Screw Terminal Barrel Jack ]  (clamped in lower-right cradle)
   (+) 5V ──┬──► Heavy 18–20 AWG Red wire ──► Waveshare Panel 5V (VH4 plug)
            │
            └──► 22 AWG Red wire ──[Optional 1N5819 diode ►|]──► ESP32 VIN (5V pin)

   (-) GND ─┬──► Heavy 18–20 AWG Black wire ──► Waveshare Panel GND (VH4 plug)
            │
            └──► 22 AWG Black wire ───────────► ESP32 GND pin

   (Optional: 1000 µF 10V/16V cap across (+) and (-), stripe/negative leg on GND)
```
> **USB Safety Reminder:** If you skip the 1N5819 diode, **always unplug the 5V barrel jack** before plugging a computer into the rear USB-C port.

### HUB75 Data Wiring (Soldered Directly to 30-Pin ESP32-WROOM-32)
**Pro Tip:** Keep the 16-pin HUB75 plug attached on the panel side! Cut the *far* end off the included HUB75 ribbon cable, strip ~4 mm of each wire, slide a short piece of heat-shrink tubing on, and solder directly to the ESP32 pins below. That way you can still unplug the panel from the ESP32 in 1 second.

| HUB75 Signal | ESP32 GPIO |
|---|---|
| `R1` | **GPIO 25** |
| `G1` | **GPIO 26** |
| `B1` | **GPIO 27** |
| `R2` | **GPIO 14** |
| `G2` | **GPIO 13** |
| `B2` | **GPIO 33** |
| `A` | **GPIO 23** |
| `B` | **GPIO 22** |
| `C` | **GPIO 21** |
| `D` | **GPIO 19** |
| `E` | *(not connected)* |
| `CLK` | **GPIO 18** |
| `LAT` | **GPIO 4** |
| `OE` | **GPIO 32** |
| `GND` | **GND** |

---

## 5. Step-by-Step Assembly
1. **Join the Front Frame:** Insert `Alignment_Pin_1` and `Alignment_Pin_2` into the center-seam holes of `Frame_Left`, slide `Frame_Right` onto them, and bolt the top & bottom center flanges together with **2× M3×12 screws + M3 nuts**.
2. **Pre-load M3 Nuts:** Slide the **8× M3 hex nuts** into the side slots of the 8 perimeter screw bosses on the frame, and drop **2× M3 hex nuts** into the bottom traps of the barrel jack cradle lugs.
3. **Drop In the LED Panel:** Lay the joined frame face-down on a soft towel. Drop the Waveshare P4 64×32 panel face-down into the frame (bezel side down). Verify the panel sits flush against the front lip.
4. **Install & Clamp the Barrel Jack:**
   * Land your 5V (panel red + ESP32 red) and GND (panel black + ESP32 black) wires into the green screw terminals (`+` and `-`) and tighten firmly.
   * Drop the barrel jack adapter into the lower-right cradle so the cylindrical nose seats cleanly in the right side wall cutout and the green block presses flush against the solid rear backstop (routing wires through the notch).
   * Bolt `Barrel_Clamp` down over the neck with **2× M3×10 screws**.
5. **Mount the ESP32:**
   * Drop **2× M3 hex nuts** into `ESP32_Cradle` and bolt the cradle onto the inside of `BackCover_Left` with **2× M3×8 screws**.
   * Snap your wired 30-pin ESP32-WROOM-32 into the cradle with the **USB-C port facing the rear cutout** and soldered pins facing inward toward the open cavity.
   * Plug the HUB75 ribbon cable into the panel's `IN` port and the 5V harness into the panel's power socket.
6. **Test Before Closing:** Plug in the 5V 4A supply and verify the display lights up and connects to WiFi cleanly.
7. **Close the Back Covers:** Lay `BackCover_Left` and `BackCover_Right` onto the frame (their internal clamping ribs will gently sandwich the panel against the front bezel) and secure with **8× M3×10 screws**.
8. **Tabletop or Wall Mount:**
   * **Tabletop:** Slide `Foot_Left` and `Foot_Right` into the bottom dovetail slots from the rear until they hit the rear stop (7° backward tilt).
   * **Wall Mount:** Slide the feet off and hang on two drywall screws/nails spaced **164 mm apart** using the rear keyhole slots.
