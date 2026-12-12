# Architecture & Engineering Reference

This document describes the internal architecture, memory safety guarantees, networking resilience, persistence model, and display pipeline of the ESP32 Sports Scoreboard firmware.

---

## Module Map

| File | Responsibility |
|---|---|
| `src/main.cpp` | Boot flow, WiFi/AP startup, NTP time sync, OTA rollback confirmation, Core 0 `netTask`, Core 1 `loop()`, watchdogs |
| `include/Config.h` | Hardware pins, compile-time limits, `LeagueId` metadata, POD `GameInfo`, `Settings`, global mutex (`LockGuard`), `netTask` watchdog heartbeat |
| `include/SportsFetcher.h` | ESPN HTTPS JSON streaming (`HTTP/1.0` full boards + `HTTP/1.1` keep-alive fast single-event polling), conference/favorite discovery, drama/marquee detection, stale-regression guard |
| `include/RotationEngine.h` | Zero-heap live-first & 4-tier date-aware game scheduler (featured splits, halftime/break peeks, thriller peeks, manual pin) |
| `include/DisplayRenderer.h` | 64×32 layout engine for live/pregame/final cards, splash screen with boot IP, idle clock, score flashes, status & broadcast badges |
| `include/FrameBuffer.h` | 64×32 RGB888 software framebuffer, HUB75 DMA panel output (`USE_HUB75=1`), serial frame streamer (`ENABLE_SERIAL_STREAM=1`), RGB565 web mirror export, primary-first HSV LED color calibration |
| `include/Font5x7.h` | Compact 5×7 and 3×5 bitmap pixel fonts tuned for 64×32 legibility |
| `include/WebPortal.h` | Single-page HTML/CSS/JS Web Portal (`INDEX_HTML`, `SETUP_HTML`), ESP32 `WebServer` REST API, CSRF origin checks, async WiFi scanning, mDNS |
| `include/CaptiveDns.h` | Lightweight DNS server (`UDP 53`) redirecting all domains to `192.168.4.1` during `Scoreboard-Setup` AP mode |
| `include/StorageManager.h` | Settings serialization/validation and ESP-IDF NVS (`Preferences`) persistence with one-time LittleFS migration + read-back verification |
| `include/RemoteUpdater.h` | `AppState` shared state and secure GitHub Releases OTA updater (`RootCerts.h` TLS verification, URL allowlist, streaming SHA-256) |
| `include/RootCerts.h` | Bundled root CA certificates used strictly for GitHub OTA HTTPS connections |
| `test/test_core.cpp` | Host-compiled (`g++`) native C++17 unit test suite covering rotation, priorities, LED colors, layout widths, stale-data guard, and semver |
| `simulator/matrix_sim.py` | Desktop Python GUI mirroring the 64×32 matrix over USB serial or WiFi (`/api/frame`) |

---

## Dual-Core Runtime Model

```text
┌─────────────────────────────────────────────┐     ┌───────────────────────────────────────────────┐
│               Core 0: netTask               │     │            Core 1: Arduino loop()             │
│  (16 KB stack, priority 1, FreeRTOS task)   │     │      (~30 FPS display + WebServer + WDT)      │
├─────────────────────────────────────────────┤     ├───────────────────────────────────────────────┤
│ • Boot WiFi/NTP wait + OTA firmware check   │     │ • portal.loop() (WebServer + CaptiveDNS)      │
│ • Full/filtered ESPN scoreboard sweeps      │     │ • BOOT button (5s WiFi reset) & WiFi monitor  │
│ • Fast single-event focus polling (3-4s)    │     │ • RotationEngine::current() (zero heap)       │
│ • Sets app().netTlsBusy during active TLS   │     │ • DisplayRenderer::drawGame() -> FrameBuffer  │
│ • Yields immediately on netPauseUntilMs     │     │ • fb.flush(brightness) -> HUB75 DMA / Serial  │
│ • 3-strike WiFi bounce / reboot self-heal   │     │ • Monitors 90s netTask software watchdog      │
└──────────────────────┬──────────────────────┘     └───────────────────────┬───────────────────────┘
                       │         Shared AppState (LockGuard mutex)          │
                       └──────────────────────────┬─────────────────────────┘
                                                  ▼
                                 settings, games[], pinnedGameKey,
                                 activeGameKey, netPauseUntilMs, netTlsBusy
```

- **Cross-core synchronization:** Shared `Settings`, `games` vector, and status strings are protected by a recursive FreeRTOS mutex (`LockGuard`).
- **Watchdogs:**
  - **Core 1 hardware WDT:** `esp_task_wdt_init(30, true)` automatically reboots if Core 1 ever locks up for >30 seconds.
  - **Core 0 software WDT:** `netTask` updates `kickNetWatchdog()` on every loop and HTTP read; Core 1 reboots cleanly if `netTask` stalls for >90 seconds.
  - **OTA rollback timer:** `esp_ota_mark_app_valid_cancel_rollback()` runs only after 20s of healthy runtime (10s in AP mode).

---

## Memory, Heap & lwIP Stability Design

ESP32 DevKits have ~320 KB total DRAM (~160 KB free after WiFi + HUB75 DMA initialization), and ESP32 Arduino's lwIP stack is compiled with `16` max sockets, `16` max active TCP PCBs, and a `5760`-byte TCP send buffer. Several deliberate mechanisms keep the board stable 24/7:

1. **Zero-heap hot path:**
   - `GameInfo` is strictly `std::is_trivially_copyable` (verified by `static_assert` in `test/test_core.cpp`) — fixed `char[]` buffers, zero `String` members.
   - `RotationEngine` uses reusable stack/member `FixedList<T, 96>` arrays instead of `std::vector`, eliminating ~300 `malloc`/`free` calls per second on Core 1.
   - `loop()` copies only primitive schedule fields on each 30 FPS tick.
2. **TLS memory & heap headroom:**
   - Public read-only ESPN JSON fetches use `setInsecure()` (saving ~16 KB per TLS handshake and avoiding Akamai CDN X509 stalls), while GitHub OTA keeps strict `ROOT_CA_CERTS` + SHA-256 verification.
   - `pollFastFocus()` copies only the 1–4 focus live games (not the full board) and closes `fastClient` whenever free heap drops below 60 KB.
   - Before fetching favorite `/teams/<id>` endpoints in `poll()`, `SportsFetcher` calls `freeSecondaryCaches()` (`tomCache`, `yestCache`, `confPool`) if free heap < 82 KB or `maxAlloc` < 55 KB, preventing mbedTLS `-32512` memory allocation failures.
   - `out` board capacity is bounded (`maxGames` capped at 40 non-favorites + up to 12 favorites = 52 max games).
3. **lwIP anti-wedge & settings-save protection:**
   - Core 0 sets `app().netTlsBusy = true` (via RAII `TlsBusyGuard`) around every outbound TLS request and paces consecutive ESPN requests with a `100 ms` delay so lwIP reclaims TCP pbufs/PCBs cleanly.
   - While `netTlsBusy` is true (or free heap is low), `/api/frame` and `/api/games` return an instant `204 No Content` so Core 1 never contends with Core 0's mbedTLS socket for lwIP TX buffers.
   - Opening `/`, `GET /api/settings`, or `POST /api/settings` sets `app().netPauseUntilMs` (`2.5s` on load, `8s` on save), causing `SportsFetcher` to immediately yield mid-sweep without overwriting `app().games`.
   - The Web Portal JS serializes all background polls (`frame`, `info`, `loadGames`) behind a single `httpBusy` lock, pauses `/api/frame` when the tab is hidden or for `12s` after saving, and uses an `8s` `AbortController` timeout with automatic retry on `POST /api/settings`.
4. **Automatic WiFi/lwIP self-healing:**
   - If `SportsFetcher::poll()` hits **3 consecutive HTTPS/DNS failures** in a single sweep (not due to a settings pause), it bails out immediately with `net fail`.
   - On strike 1, `netTask` bounces WiFi (`WiFi.disconnect(false)` → `400 ms` → `WiFi.reconnect()`).
   - On strike 2, `netTask` triggers a clean `ESP.restart()` so a board can never sit zombie-offline while `WiFi.status() == WL_CONNECTED`.

---

## Settings Persistence (NVS)

Settings are stored per board in ESP-IDF Non-Volatile Storage (`Preferences`) rather than LittleFS to avoid flash-write watchdog stalls and survive OTA firmware updates cleanly:

- **Namespace `"cfg"`, key `"json"`:** Full JSON-serialized `Settings` object, written and immediately read back to verify persistence before `POST /api/settings` returns HTTP 200.
- **One-time migration:** On first boot after upgrading from older LittleFS-based firmware, `StorageManager::load()` migrates `/settings.json` from LittleFS into NVS automatically.
- **Namespace `"wifi"`:** Stores `ssid`, `pass`, and the generated per-device 8-character `ap_pass`. Holding the `BOOT` button for 5s clears only `ssid`/`pass`.
- **Factory defaults:** New boards start with zero hardcoded personal favorites (`setDefaultFavorites` clears the list), `hostname = "scoreboard"`, and default leagues enabled (`NFL`, `CFB`, `MBB`, `WBB`, `WNBA`).

---

## Display & Primary-First LED Color Calibration

`FrameBuffer::boostLedColor()` converts each team's ESPN primary (and optional alternate) hex color into HSV space and calibrates it specifically for 64×32 HUB75 RGB LED panels:

- **Primary-first fidelity:** Always prefers the team's true primary color over alternate colors, only falling back to an alternate when the primary is near-black/unreadable (or when both teams would collide visually).
- **Hue-aware brightness & saturation shaping:** Lifts dark navies, forest greens, maroons, purples, and teals into the readable LED luminance band without washing out golds, oranges, or reds into white/pink.
- **Unit-tested palette:** `test/test_core.cpp` verifies calibrated RGB outputs for historically tricky teams (`FLA`, `JAX`, `PHI`, `GB`, `MSU`, `FSU`, `BAL`, `HOU`, `PIT`, `LV`).

---

## Development & Verification Workflow

1. **Native C++ unit tests** (fast, runs on desktop without hardware):
   ```powershell
   g++ -std=c++17 -O2 -I test -I include test\test_core.cpp -o test\test_core.exe
   .\test\test_core.exe
   ```
2. **Desktop simulator** (`esp32_sim` streams raw frames over USB serial at 921600 baud, or mirrors any board via `--host <ip>`):
   ```powershell
   python -m platformio run -e esp32_sim -t upload
   python simulator/matrix_sim.py
   ```
3. **Hardware build (`esp32_hub75`)**:
   ```powershell
   python -m platformio run -e esp32_hub75 -t upload --upload-port COM3
   ```
