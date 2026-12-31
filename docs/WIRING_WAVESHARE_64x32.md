# Wiring, Panel Setup & OTA Releases

## ESP-WROOM-32 DevKit to Waveshare 64×32 RGB LED Matrix (HUB75)

Works on 30-pin and 38-pin ESP32 DevKits. All pins are safe outputs (no strapping, flash, or input-only pins).

| HUB75 Signal | ESP32 GPIO | Notes |
|---|---|---|
| R1 | 25 | Upper half red |
| G1 | 26 | Upper half green |
| B1 | 27 | Upper half blue |
| R2 | 14 | Lower half red |
| G2 | 13 | Lower half green |
| B2 | 33 | Lower half blue |
| A | 23 | Row address bit 0 |
| B | 22 | Row address bit 1 |
| C | 21 | Row address bit 2 |
| D | 19 | Row address bit 3 |
| E | *Not connected* | 64×32 panels are 1/16 scan (A–D only) |
| CLK | 18 | Pixel clock |
| LAT | 4 | Latch |
| OE | 32 | Output enable |
| GND | GND (any) | Common ground with 5V power supply |

- **GPIO 0 (BOOT button)** is left free: hold it for **5 seconds** to request setup, then release it to reboot into `Scoreboard-Setup` AP mode.
- For full 3D-printed enclosure assembly and physical cable routing, see [enclosure/prototype_2/ASSEMBLY_AND_WIRING.md](../enclosure/prototype_2/ASSEMBLY_AND_WIRING.md).

---

## Power & Signal Integrity

- Power the HUB75 panel from a dedicated **5V 4A** (or higher) power supply via its power connector. **Never** power the panel from the ESP32 USB or 3.3V pin.
- Tie the 5V supply **GND** to the ESP32 **GND**.
- Power the ESP32 either via USB **or** from the 5V supply into `VIN`/`5V` — not both simultaneously unless your board has diode isolation.
- HUB75 logic works directly at 3.3V on most panels. If you see flicker or ghosting, add a **74HCT245** 3.3V-to-5V level shifter.
- If the panel displays garbled or dim rows (common on FM6126A shift-register panels), verify the panel driver and adjust the active cfg.driver assignment in `include/FrameBuffer.h`.

---

## Flashing Firmware Over USB

- **Desktop simulator build (`USE_HUB75=0`, serial stream enabled):**
  ```powershell
  python -m platformio run -e esp32_sim -t upload
  ```
- **Real 64×32 LED panel build (`USE_HUB75=1`):**
  ```powershell
  python -m platformio run -e esp32_hub75 -t upload --upload-port COM3
  ```

---

## Publishing an OTA Firmware Update (GitHub Releases)

Scoreboards check `remote/version.json` on GitHub on power-on (once WiFi and NTP time are ready) and every 6 hours afterward, or on demand via **Check firmware** in the Web Portal.

1. Run the native unit tests:
   ```powershell
   g++ -std=c++17 -O2 -I test -I include test\test_core.cpp -o test\test_core.exe
   .\test\test_core.exe
   ```
2. Bump `FW_VERSION` in `platformio.ini` (for example `"1.5.8"`).
3. Build **both** environments:
   ```powershell
   python -m platformio run -e esp32_sim
   python -m platformio run -e esp32_hub75
   ```
4. Compute lowercase SHA-256 hashes for both binaries:
   ```powershell
   (Get-FileHash .pio\build\esp32_sim\firmware.bin -Algorithm SHA256).Hash.ToLower()
   (Get-FileHash .pio\build\esp32_hub75\firmware.bin -Algorithm SHA256).Hash.ToLower()
   ```
5. Commit the tested source and push it to main. Keep the previous manifest active.
6. Tag the source revision. Publish the matching GitHub release with firmware_sim.bin and firmware_hub75.bin. Download both and verify their lengths and SHA-256 hashes independently.
7. Only after verification, update remote/version.json with the new version, release URLs and digests. Push that manifest change to main and check the public raw file. This step enables automatic delivery.

### OTA Safety Guarantees
- **Firmware-only:** OTA updates never modify per-board settings (favorites, leagues, hostname, brightness, or WiFi credentials), which live in NVS.
- **Verified before flashing:** `RemoteUpdater` enforces strict TLS root CA verification (`include/RootCerts.h`), allowlists only `https://github.com/bnels23/SportsScoreboard/releases/download/...` URLs, and verifies the streaming SHA-256 digest before finalizing the OTA partition.
- **Game-aware checks** — Use **Check for updates** to see the available release and **Install now** to confirm a restart, even during a live game. The first automatic check after power-on can install during live play. Background checks defer during featured games and retry after 15 minutes. On firmware 1.6.10 the old **Check for updates** button can install immediately.
- **Rollback** — On a rollback-enabled bootloader, the application defers confirmation until local startup checks pass. Recovery requires a bootable prior slot. Validate both slots on the actual production hardware before relying on recovery.
