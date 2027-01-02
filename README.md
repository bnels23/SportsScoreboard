# Sports Scoreboard (ESP32 + 64×32 HUB75)

An ESP32-powered live sports scoreboard for a **64×32 RGB HUB75 LED matrix** (with a desktop USB/WiFi simulator for development without a panel). It pulls live scores, schedules, rankings, and broadcasts directly from ESPN's public scoreboard APIs, renders crisp team-colored cards with live game clocks and score flashes, hosts a local Web Portal for per-board configuration, and supports secure automatic OTA firmware updates from GitHub Releases.

---

## Features

- **9 selectable leagues** include NFL, College Football (CFB), Men's College Basketball (MBB), Women's College Basketball (WBB), WNBA, MLB, NBA, NHL and PGA Tour. Each can be enabled and reordered independently.
- **Broadcast sync** delays every live game by 20 seconds by default. Adjust **Settings → Broadcast sync → Custom → All games** to match your TV, choose **Automatic** for station rules or choose **Off** for immediate scores.
- **PGA Tour** starts off. Open **Leagues → PGA Tour → Save all** to show the three leaders, tournament totals and holes completed. Majors get the most display time, other featured events get extra time and regular tournaments use the normal rotation. [Tournament priorities and scoring](docs/ROTATION_AND_API.md#pga-tour)
- **Live rotation and halftime scores**
  - In December and January, enabled college football coverage with the game priority boost checks a short daily scoreboard first. A live playoff game can appear while favorites load in league order. Confirmed live favorites take precedence. Your broadcast delay still applies.
  - When all the action pauses for [halftime or another intermission](docs/ROTATION_AND_API.md#halftime-and-end-of-period), the board recaps the day's finals. At the default seven seconds per game, it shows up to eight results between halftime check-ins or three during short breaks. Refreshes bring in more scores from busy leagues. The next group picks up where the last one left off, even across separate breaks. Live play returns as soon as the restart clears broadcast sync.
  - The recap day changes at 5 a.m. in the board's time zone, so a late game can keep the evening's results past midnight. A newly finished game gets one flashing **FINAL** turn. Later recaps show the score steadily.
  - Live favorites come first. **Settings → Leagues → Game priority** lets you include NFL primetime with favorites and choose which leagues get extra time after favorites. Ranked matchups, playoffs and golf majors cannot interrupt a playing favorite.
  - When a favorite takes a break, the board stays with the other playing favorites. If none are playing, it rotates through all other active games until a favorite returns.
  - [Timeout rotation](docs/ROTATION_AND_API.md#timeouts-and-commercial-breaks) covers favorites and featured games across sports. Football includes scoring breaks and likely commercials after possession changes. A pin always wins.
  - Non-live slates run one clean date-aware pass in 4 tiers (favorites today/finals → other leagues today/finals in your league order → favorites later this week → other leagues later this week).
- **Conference-Aware College Coverage:** College favorites automatically pull from their conference scoreboard so mid-major / non-Top-25 teams stay live even when ESPN's default Top-25 scoreboard omits them. Optional Power 4/5 coverage and preferred conference boosts are configurable per board.
- **Local Web Portal (`http://scoreboard.local`):**
  - Live 64×32 LED matrix mirror, active game queue with manual **Pin** and **Next game** controls.
  - Team search across the eight team leagues (backed by `remote/teams.json`) plus manual ESPN ID entry. Pin an individual tournament from **Games**.
  - Per-board brightness, rotation dwell (`3–30s`), max games (`10–40`), time zone, **Dim mode**, **Quiet hours**, custom `.local` mDNS hostname, and WiFi setup.
  - Settings are stored locally per board in **ESP32 NVS** (persisted across reboots and firmware updates).
- **Team colors** — The two stripes use a [reviewed palette](docs/team-colors/audit.md) by league and team ID. Dark colors retain their hue, black stays faintly lit, and a final score keeps both teams’ colors intact.
- **Recovery and OTA** — Watchdogs monitor both tasks. ESPN requests verify TLS certificates. GitHub firmware downloads use TLS and SHA-256, with confirmation deferred until local startup checks pass. In **Settings → Board updates**, choose **Check for updates** to see the available version. **Install now** asks before interrupting a live game and works even with automatic updates off. With automatic updates enabled, the first check after power-on can also install during play. Routine checks wait for featured games to finish.

---

## Quick Start

### Option A: Test on Your PC (No LED Panel Needed)
1. Plug an ESP32 DevKit into your PC with a **data** USB cable.
2. Build and flash the simulator firmware:
   ```powershell
   python -m platformio run -e esp32_sim -t upload
   ```
3. Launch the live LED matrix simulator (or double-click `Launch_Simulator.bat` on Windows):
   ```powershell
   python simulator/matrix_sim.py
   ```
   Use `--port COMx` to pick a specific serial port, or `--host <ip>` to mirror a board over WiFi.

### Option B: Flash to a Real 64×32 HUB75 Panel
See [docs/WIRING_WAVESHARE_64x32.md](docs/WIRING_WAVESHARE_64x32.md) for the GPIO pinout and 5V/4A power wiring, then flash:
```powershell
python -m platformio run -e esp32_hub75 -t upload
```

---

## First-Time WiFi Setup

1. On first boot (or if saved WiFi is unreachable), the display cycles `SETUP WIFI`, `JOIN SCOREBOARD SETUP`, a unique 8-character password, and `OPEN 192.168.4.1`.
2. Join the **`Scoreboard-Setup`** WiFi network from your phone or laptop using the password shown on the display.
3. Open `http://192.168.4.1` (captive portal opens automatically on most phones), pick your WiFi network, enter the password, and click **Save & connect**.
4. Once connected, the board shows its IP address on the animated splash screen until the first game is ready. If there are no games, it shows the clock. You can also reach the board at **`http://scoreboard.local`** (or `http://<custom-hostname>.local` if renamed).
   The dashboard allows edits without a pairing code. Use a trusted network where everyone who can reach the board may change its settings.

5. **Add a location** — Open **Settings → WiFi & board name → Add WiFi network** or hold BOOT for five seconds and release. Repeat steps 2–3. The board remembers up to eight networks, tries the most recent first, and returns to setup if none connect. It retries after five minutes. A failed password leaves working credentials intact. When full, forget an inactive network before adding another.
6. **Idle clock** — Disable every league and save to show only the clock after time sync. Brightness changes also take effect on Save.

---

## Documentation

| Document | Contents |
|---|---|
| [docs/WIRING_WAVESHARE_64x32.md](docs/WIRING_WAVESHARE_64x32.md) | HUB75 GPIO pinout, 5V/4A power wiring, panel troubleshooting, and publishing OTA firmware releases |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Dual-core firmware architecture, memory & lwIP safety, NVS persistence, OTA security, LED color engine, and unit tests |
| [docs/ROTATION_AND_API.md](docs/ROTATION_AND_API.md) | Complete game rotation priority rules, halftime/thriller behavior, and Web Portal REST API reference |
| [enclosure/prototype_1/ASSEMBLY_AND_WIRING.md](enclosure/prototype_1/ASSEMBLY_AND_WIRING.md) | 3D-printed enclosure v1 assembly, Bambu P1S `.3mf` / `.stl` files, and wiring guide |
| [enclosure/prototype_2/ASSEMBLY_AND_WIRING.md](enclosure/prototype_2/ASSEMBLY_AND_WIRING.md) | 3D-printed enclosure v2 assembly, updated splice plates/back cover, and wiring guide |

---

## Building & Testing Locally

Run the portal tests from the project root using Node.js 20+ and Python 3. Install Playwright with `npm install --no-save --package-lock=false playwright`. On Windows the tests use Microsoft Edge. On other platforms run `npx playwright install chromium`. Then run `node test/test_portal.js`. Install Python 3 with Tk and pyserial for the desktop simulator.

- **Run native C++ unit tests** (rotation logic, 4-tier idle order, halftime/thriller rules, LED color calibration, layout widths, stale-data guard, semver):
  ```powershell
  g++ -std=c++17 -O2 -I test -I include test\test_core.cpp -o test\test_core.exe
  .\test\test_core.exe
  ```
- **Build both ESP32 environments:**
  ```powershell
  python -m platformio run -e esp32_sim
  python -m platformio run -e esp32_hub75
  ```
- **Test the PGA leaderboard and its portal preview** after the HUB75 build installs ArduinoJson. The native test writes the 2A frame and matching Games data to the temporary directory. The browser test uses these files when `GOLF_FRAME` is set.
  ```powershell
  g++ -std=c++17 -O2 -I test -I include -I .pio/libdeps/esp32_hub75/ArduinoJson/src test/test_golf.cpp -o "$env:TEMP/scoreboard-golf.exe"
  $env:GOLF_FRAME = "$env:TEMP/pga.rgb565"
  & "$env:TEMP/scoreboard-golf.exe"
  node test/test_portal.js
  ```
- **Flash a specific serial port:**
  ```powershell
  python -m platformio run -e esp32_hub75 -t upload --upload-port COM3
  ```

---

## Repository Layout

```text
SportsScoreboard/
├── platformio.ini             # Environments (esp32_sim, esp32_hub75), dependencies, FW_VERSION
├── partitions_ota.csv         # Dual-OTA 4MB flash partition table + NVS + LittleFS
├── src/main.cpp               # Boot, dual-core task setup, Core 0 netTask, Core 1 display/portal loop
├── include/                   # Core firmware headers (Config, SportsFetcher, RotationEngine,
│                              # DisplayRenderer, FrameBuffer, WebPortal, StorageManager, RemoteUpdater, ...)
├── web/                       # Game Time portal source, bundled by tools/portal_assets.py
├── test/                      # Native C++ unit test suite (test_core.cpp) + Arduino shim
├── simulator/matrix_sim.py    # Desktop 64x32 LED matrix simulator (USB serial or WiFi HTTP)
├── remote/
│   ├── version.json           # OTA firmware manifest (version, release URLs, SHA-256 hashes)
│   └── teams.json             # Searchable team directory fetched by the Web Portal UI
├── docs/                      # Wiring, OTA release process, architecture, rotation & API docs
└── enclosure/                 # 3D-printable enclosure CAD scripts, STLs, 3MF plates, assembly guides
```
