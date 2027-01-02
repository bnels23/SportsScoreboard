# Architecture & Engineering Reference

This document describes the internal architecture, memory safety guarantees, networking resilience, persistence model, and display pipeline of the ESP32 Sports Scoreboard firmware.

---

## Game Time display

The phone renders each pixel of the board’s 64×32 RGB565 frame as a 3D LED lens in `web/dome.js`. The dashboard polls `/api/frame` while the preview is visible. The firmware serves one compressed page with the local Diode font embedded.

## Module Map

| File | Responsibility |
|---|---|
| `src/main.cpp` | Boot flow, WiFi/AP startup, NTP time sync, OTA rollback confirmation, Core 0 `netTask`, Core 1 `loop()`, watchdogs |
| `include/Config.h` | Hardware pins, compile-time limits, `LeagueId` metadata, POD `GameInfo`, `Settings`, global mutex (`LockGuard`), `netTask` watchdog heartbeat |
| `include/SportsFetcher.h` | ESPN HTTPS JSON streaming (`HTTP/1.0` full boards + `HTTP/1.1` keep-alive fast single-event polling), conference/favorite discovery, drama/marquee detection, stale-regression guard |
| `include/Golf.h`, `GolfFeed.h`, `GolfJson.h` | Tournament priority, streaming leaderboard extraction, score formatting and the golf record for the Games queue |
| `include/RotationEngine.h` | Zero-heap live rotation, intermission recaps, four-tier idle schedule, favorites and manual pins |
| `include/Config.h`, `include/PriorityJson.h` | Per-board GamePriority rules shared by feed selection, fast polling and display, with validated partial settings updates |
| `include/DisplayRenderer.h` | 64×32 layout engine for live/pregame/final cards, splash screen with boot IP, idle clock, score flashes, status & broadcast badges |
| `include/FrameBuffer.h` | 64×32 RGB888 software framebuffer, HUB75 DMA panel output (`USE_HUB75=1`), serial frame streamer (`ENABLE_SERIAL_STREAM=1`), RGB565 web mirror export |
| `include/TeamColors.h` | League and team lookup in flash, feed fallback, dark color scaling and near-black stripes |
| `include/Font5x7.h` | Compact 5×7 and 3×5 bitmap pixel fonts tuned for 64×32 legibility |
| `include/WebPortal.h` | Game Time portal from `web/` (gzip in flash, streamed decompression for legacy clients), `SETUP_HTML`, ESP32 `WebServer` REST API, CSRF origin checks, async WiFi scanning, mDNS |
| `include/CaptiveDns.h` | Lightweight DNS server (`UDP 53`) redirecting all domains to `192.168.4.1` during `Scoreboard-Setup` AP mode |
| `include/StorageManager.h` | Settings serialization/validation and ESP-IDF NVS (`Preferences`) persistence with one-time LittleFS migration + read-back verification |
| `include/RemoteUpdater.h` | `AppState` shared state and secure GitHub Releases OTA updater (`RootCerts.h` TLS verification, URL allowlist, streaming SHA-256) |
| `include/RootCerts.h` | Bundled root CA certificates for GitHub OTA and a smaller ESPN trust store |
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
│ • Full/filtered ESPN scoreboard sweeps      │     │ • BOOT button (5s WiFi setup) & WiFi monitor  │
│ • Fast single-event polling (3, 4 or 6s)    │     │ • RotationEngine::current() (zero heap)       │
│ • Sets app().netTlsBusy during active TLS   │     │ • DisplayRenderer::drawGame() -> FrameBuffer  │
│ • Yields immediately on netPauseUntilMs     │     │ • fb.flush(brightness) -> HUB75 DMA / Serial  │
│ • Retry feeds independently of WiFi state   │     │ • Monitors 90s netTask software watchdog      │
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

ESP32 DevKits have ~320 KB total DRAM (~160 KB free after WiFi + HUB75 DMA initialization), and ESP32 Arduino's lwIP stack is compiled with `16` max sockets, `16` max active TCP PCBs, and a `5760`-byte TCP send buffer. The firmware uses these memory controls.

1. **Fixed-size rotation and game data**
   - `GameInfo` is strictly `std::is_trivially_copyable` (verified by `static_assert` in `test/test_core.cpp`) — fixed `char[]` buffers, zero `String` members.
   - The league identifies the active payload in each game. PGA Tour uses the space for the two teams to hold three leaderboard rows and tournament data. The broadcast delay queue holds 120 updates and six golf snapshots within its 4 KB budget.
   - `RotationEngine` uses byte indices into the 52-game board. Each game occupies at most one slot per cycle. Regular rotation, break coverage and one-time final flashes track separate passes. Recaps keep the last 300 league and event IDs in display order, using eight bytes per key including the current pass flag. A check-in revisits just the paused games. The display thread allocates no heap memory for rotation.
   - `loop()` copies only primitive schedule fields on each 30 FPS tick.
2. **TLS memory & heap headroom:**
   - The animated IP splash runs while scores load. Each confirmed, actively playing game in the top group enters the preallocated board through the broadcast buffer. The display holds the first turn and keeps the active key empty until the first score clears its broadcast delay. Full sweeps merge by event key. An early game leaves discovery and the automatic OTA schedule unchanged. Serial logs report uptime at the first visible game after sync and at discovery completion.
   - Small college team lookups reuse one HTTPS connection when the response has a known length. The first pass visits leagues with favorites and any opted-in NFL primetime coverage in configured league order. It reads pro scoreboards and each distinct favorite college conference, falling back to the national scoreboard if a group cannot be resolved. A team's next scheduled event alone cannot start the display. The second pass completes broader league and schedule discovery.
   - The 1 KB reader uses the ESP32 client's block read and accepts short reads. Arduino-ESP32's inherited `Stream::readBytes` calls the secure client once per byte.
   - Both ESPN paths verify the hostname and certificate using ISRG Root X1. Monitor the provider chain when releasing. GitHub OTA uses the full CA bundle and verifies the firmware digest before activation.
   - `pollFastFocus()` copies only the 1–4 focus live games (not the full board) and closes `fastClient` whenever free heap drops below 60 KB.
   - Before fetching favorite `/teams/<id>` endpoints in `poll()`, `SportsFetcher` calls `freeSecondaryCaches()` (`tomCache`, `yestCache`, `confPool`) if free heap < 82 KB or `maxAlloc` < 55 KB, preventing mbedTLS `-32512` memory allocation failures.
   - `out` board capacity is bounded (`maxGames` capped at 40 non-favorites + up to 12 favorites = 52 max games).
   - During a released intermission the fetcher reads recap history under the board lock. It ranks results as they stream in, giving unseen scores the free slots in the existing daily caches (12 team games per league, 20 for the NFL). Pins, live games and fresh or pending finals retain priority. Before publication it checks the current card again so a slow sweep can finish without cutting that turn short. The combined pool stays at 56 candidates.
   - A league with more eligible finals can refresh on the next sweep once its cached scores start appearing. At a three- or four-second dwell, a backlog shortens the sweep wait to 15 seconds. The board uses the existing league scoreboard requests. No additional per-game request is needed to retrieve a final.
   - If a team game continues past midnight, daily team feeds keep the evening in the main cache until the last such game finishes or 5 a.m. local time. The smaller secondary cache checks the new date for early starts. Swapping request dates preserves the evening's result capacity within the same memory limits.
   - Golf scoreboards can exceed 1 MB. `Golf::LeadersReader` passes the overall competition and its first three competitors to ArduinoJson and replaces each round's hole array with a count of posted scores. It consumes the remaining bytes so later tournaments and event status are still available. The golf cache holds at most three events.
3. **lwIP anti-wedge & settings-save protection:**
   - Core 0 sets `app().netTlsBusy = true` (via RAII `TlsBusyGuard`) around every outbound TLS request and paces consecutive ESPN requests with a `100 ms` delay so lwIP reclaims TCP pbufs/PCBs cleanly.
   - The queue yields during TLS or below 55,000 free bytes. A deferred request gets a short retry window between TLS calls. The mirror can return a preallocated frame during TLS with at least 46,000 free bytes. Setup and pairing suppress mirror output.
   - Settings writes request a 1.2-second pause. Reads do not pause feeds. Browser reads time out after 4.5 seconds. The dashboard reports last successful preview, queue and status ages.
4. **Recovery and OTA**
   - ESPN failures retain the last board and retry independently of WiFi. An empty league set intentionally displays the idle clock. Missing time triggers another NTP setup every minute. A sustained WiFi disconnect still triggers recovery after ten minutes.
   - The network task services due focus games between sweep requests. A new pin requests a poll at the next safe opportunity. Pins take priority within the four-game limit. A lone ordinary team game at intermission can use an otherwise idle slot for a six-second restart check. The network task selects games from the public board and polls their latest feed state. The display sees the restart only after broadcast sync releases it.
   - The oldest live observation can shorten the wait before the next sweep. The target is 75 seconds from that observation, with a minimum 15-second gap for focus polls. The 150-second stale warning still uses actual observation times. Slow requests can delay updates.
   - If a later TLS allocation fails, the board can still apply newer observations from that sweep to existing live games by event key. Broadcast delays still apply. The lineup and last successful sweep time stay intact. The network task releases caches after the sweep returns so focus polls can run during the retry delay.
   - The Arduino verifyRollbackLater override leaves pending images unconfirmed until after hardware initialization. Failed panel, AP or network task startup requests rollback. Pending images require 20 seconds of local runtime with a recent network heartbeat, or 10 seconds in setup. Successful confirmation does not certify remote service availability.
   - An automatic firmware check follows the first full board or a two-minute fallback once time and network are ready. A manual check only offers the current release. A confirmed manual install rechecks the manifest and requires another choice if the offered version changed. Manual installs and the first check after a power-on with automatic updates enabled may install during featured games. Later automatic checks, retries and recovery boots defer during featured games.
   - The updater checks byte-addressable internal memory before opening each firmware connection. While updating, the Games queue yields as it does during score fetches. Manual checks and installs can release feed caches to make room without clearing the display.
   - If a firmware connection fails before any response (`HTTPClient` code `-1`), the updater closes the connection and tries the same URL again after 750 ms and then 2 seconds. The release and asset hosts share those two retries. Each request checks WiFi, the host allowlist and TLS. A valid size and an open stream are required before writing. HTTP error responses, interrupted transfers and failed image verification end the attempt without restarting the write.

---

## Settings Persistence (NVS)

Settings are stored per board in ESP-IDF Non-Volatile Storage (`Preferences`) rather than LittleFS to avoid flash-write watchdog stalls and survive OTA firmware updates cleanly:

- **Namespace `"cfg"`, key `"json"`:** Full JSON-serialized `Settings` object, written and immediately read back to verify persistence before `POST /api/settings` returns HTTP 200.
- **One-time migration:** On first boot after upgrading from older LittleFS-based firmware, `StorageManager::load()` migrates `/settings.json` from LittleFS into NVS automatically.
- **WiFi storage** — A versioned 780-byte table holds up to eight networks in NVS. Legacy credentials migrate at boot. New credentials are staged separately until the station connects. Successful networks move to the front. The board reads the table on demand and only writes it when it changes. Each setup session generates a new eight-character passphrase. Holding BOOT for five seconds requests setup once.
- **Factory defaults:** New boards start with zero hardcoded personal favorites (`setDefaultFavorites` clears the list), `hostname = "scoreboard"`, and default leagues enabled (`NFL`, `CFB`, `MBB`, `WBB`, `WNBA`).

---

## Display and team colors

`teamLedColors()` in `include/TeamColors.h` looks up the ESPN team ID in a sorted, flash-resident table. College sports share a school namespace. Each professional league has its own namespace. The fetcher stores both stripe colors for each side. Top-25 ranks fit in one byte each, so the additional colors leave the size of `GameInfo` unchanged.

- The stripes occupy columns 0–1 and 2–3. The rank or abbreviation begins at column 6. Team black uses `LED_TEAM_BLACK` (`#282828`) so the stripe stays faintly lit. The other color carries the first stripe and the name.
- Other dark stripes and letters use proportional RGB scaling with minimum peak channels of 120 and 160 respectively. A scoring pulse briefly lights both stripes. A final score preserves both stripes and the name. The score, caret, rank and divider convey the result.
- Unlisted teams use valid feed colors. A missing or duplicate second color defaults to team black. Completely unknown teams use a light gray name and a near-black accent.
- The [palette audit](team-colors/audit.md) covers source selection, rebuilding the firmware table and portal text tints, and the native test of every captured team in four game states.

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
