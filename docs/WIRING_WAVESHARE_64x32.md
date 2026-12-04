# Wiring: ESP-WROOM-32 DevKit to Waveshare 64x32 RGB LED Matrix (HUB75)

Works on 30-pin and 38-pin ESP32 DevKits. All pins are safe outputs (no strapping/flash/input-only pins).

| HUB75 signal | ESP32 GPIO |
|---|---|
| R1 | 25 |
| G1 | 26 |
| B1 | 27 |
| R2 | 14 |
| G2 | 13 |
| B2 | 33 |
| A | 23 |
| B | 22 |
| C | 21 |
| D | 19 |
| E | not connected (64x32 is 1/16 scan) |
| CLK | 18 |
| LAT | 4 |
| OE | 32 |
| GND | GND (any) |

GPIO 0 (BOOT button) is left free: hold it 5 seconds to forget WiFi and re-enter setup mode.

## Power
- Power the panel from a **5V 4A** supply via its power connector. Never power it from the ESP32 USB/3V3.
- Tie the supply GND to the ESP32 GND. The ESP32 can be powered by USB or from the 5V supply into VIN/5V (not both at once).
- HUB75 logic is fine at 3.3V on most panels. If you see flicker, add a 74HCT245 level shifter.
- If the panel shows garbage or dim rows, uncomment the `FM6126A` driver line in `include/FrameBuffer.h`.

## Switching from simulator to real panel
```
python -m platformio run -e esp32_hub75 -t upload
```

## Publishing an update to grandpa's house
1. Bump `FW_VERSION` in `platformio.ini` (e.g. 1.0.3) and build both envs.
2. Copy `.pio/build/esp32_sim/firmware.bin` -> `firmware_sim.bin`, `.pio/build/esp32_hub75/firmware.bin` -> `firmware_hub75.bin`.
3. Compute the SHA-256 hashes (required by the scoreboard before flashing):
   ```powershell
   Get-FileHash firmware_sim.bin, firmware_hub75.bin -Algorithm SHA256
   ```
4. `gh release create v1.0.3 firmware_sim.bin firmware_hub75.bin`
5. Update `remote/version.json` (`version`, `url_sim`, `url_hub75`, `sha256_sim`, `sha256_hub75`) and push to `main`.
Scoreboards verify TLS certificates, allowlisted GitHub release URLs, and SHA-256 hashes on power-on and every 6 hours, and never reboot during a live favorite/top game.

## Changing teams/leagues remotely
Edit `remote/config.json`, **increase `configVersion`**, push to `main`. WiFi settings are never touched.
