# Game Rotation Rules & Web Portal REST API

## Game Rotation Priority Rules

`RotationEngine` (`include/RotationEngine.h`) evaluates the current board state on every frame and selects what to display using a live-first, date-aware hierarchy.

### Startup and refreshes

The first poll starts tracking live games. The board displays **LOADING SCORES** while the full sweep checks favorites and conference schedules. If the sweep fails and the first poll found games, rotation starts with the available scores. A successful retry keeps the current game and its timer.

The board remembers which games it has shown in the current pass by event key. When priorities change, it skips those games until the pass finishes. If the current game leaves the rotation, the board picks the first eligible game it hasn't shown yet. Changing favorites or league order intentionally starts a new pass.

### Case 0: Manual Pin Override
- If a game is pinned from the Web Portal (`POST /api/pin`), it stays locked on screen until unpinned, manually skipped (`Next game`), or the game leaves the board.

### What Counts as a "Featured / Marquee" Game?
A game is **featured** (`isFeatured`) if it is either:
- **Favorite team** (any team added in your Web Portal Favorites list), or
- **Marquee game** (`isPrimetime`):
  - **NFL:** Primetime games (TNF, SNF, MNF, standalone national windows, `PRIME`/`NBC`/`ESPN`/`ABC`/etc.) and all NFL Playoffs.
  - **CFB:** CFP/Playoff/Championship games, nationally broadcast Top-25 vs. Top-25 matchups, and nationally broadcast primetime ranked games.
  - **MBB / WBB:** Any **Top-25 vs. Top-25** matchup, plus NCAA Tournament / March Madness games.
  - **WNBA / MLB / NBA / NHL:** Postseason / playoff games.

### Mode 1: Solo Featured Live Game
- Stays **100% locked** on screen during active play and timeouts.
- A visible game entering a break gets a fresh display interval. If the feed advances directly to the next quarter at its full starting clock, the board shows the latest score with **END Q1**, **HALF** or **END Q3**. This requires a previous observation of the preceding quarter. The live clock returns as soon as the clock moves or football play data shows that play has resumed.
- During a break, the board checks up to three other live games before returning to the featured game. If none are live, it checks finals or today's upcoming games. Each group continues through the list.
- **Final-2-Minute Thriller Peek:** If another live game is in the **final 2:00 of regulation or OT** and within **1 possession** (≤7 pts football, ≤3 pts basketball, ≤1 goal hockey), the board briefly peeks at it (~6s) unless the featured game itself is in crunch time.

### Mode 2: Multiple Featured Live Games
- Two favorites, or a favorite and a primetime or playoff NFL game, share time evenly during active play. An off-screen score can bring a featured game forward after six seconds on the current game. With three or more cards, this applies only to featured games still waiting for a turn in the current pass.
- **Favorite + Other Marquee (e.g., Top-25 vs. Top-25):** Favorite dominates (**~75–80%**) with periodic quick checks to the marquee game.
- **Multiple Non-Favorite Marquee Games:** Alternate evenly with extra dwell for **Crunch Time** and **Upset Alert** games, preferring active play over paused/break games.

### Mode 3: Regular Live Games Only (No Featured Game Live)
- Live games lead, ordered by **excitement/priority** (Crunch Time and Upset Alerts boosted; late blowouts demoted).
- **Light live slate (1–3 live games):** Shows live games plus Tier 1 (favorite finals/today) and Tier 2 (today's finals/upcoming) so early-morning or sparse slates still show the rest of the day.
- **Heavy live slate (4+ live games):** Focuses tightly on live games plus Tier 1 (favorite finals/today).

### Mode 4: Idle (No Live Games) — 4-Tier Date-Aware Single Pass
Runs one clean pass in priority order without repetitive favorite heartbeats:
1. **Tier 1:** Favorite teams — recent finals & playing today.
2. **Tier 2:** Other enabled leagues — recent finals & playing today (ordered by your **League Order**).
3. **Tier 3:** Favorite teams — upcoming later this week (soonest first).
4. **Tier 4:** Other enabled leagues — upcoming tomorrow / later this week (soonest first, League Order tiebreaker; shown when today's slate isn't already busy).

### Previous-Day Final Clearing & Fresh Finals
- **Fresh Featured Final:** When a featured game finishes, it gets a brief celebratory dwell window before transitioning into the normal rotation.
- **Previous-Day Final Clearing:** Once the next day's games start, previous-day finals clear out of live-slate rotations so yesterday's scores don't clutter today's live games.

---

## Broadcast sync

Open **Settings → Broadcast sync**. Automatic uses the first station ESPN lists for each game, including unpinned games. ESPN+ college basketball starts at 15 seconds and other ESPN+ games at 10 seconds. Unmatched games have no added delay. These are tunable estimates because the board cannot measure the latency of the TV or streaming device.

Use **−** or **+** to adjust one second at a time. Tap a station to edit its sport, station or delay, or to remove the rule. **Add rule** accepts any of the eight sports and a station, including **Any station**. Specific station and sport pairs take priority over station defaults, then sport defaults, then a rule for all games. A zero-second rule overrides broader rules. The order of the list has no effect. **Custom** sets a single delay for every game. **Off** releases any waiting updates immediately when saved. Both retain the automatic rules. Use **Save all** to apply changes or **Undo all** to discard them.

The board delays score, status, clock, possession, score flashes and the live-to-final transition together. The Games list uses the same public scores. A new live game shows **SYNCING** until the first delayed update is ready. Increasing the delay holds the current score until the next eligible update. Decreasing it can skip forward. Games first discovered as completed show their final score immediately.

The local `broadcastSync` setting contains `mode` (`auto`, `custom` or `off`), `seconds` for Custom and up to 20 unique `[station, sport, seconds]` rules. Delays are whole seconds from 0 to 60. Use the normalized `broadcast` code from the games endpoint and the settings league key, or `*` to match any. Omit the entire setting to keep existing values. New boards and older saved settings start on Automatic.

## Web Portal REST API

All endpoints are served on port `80` by `WebPortal` (`include/WebPortal.h`). Every `POST` endpoint enforces same-origin CSRF validation (`Origin` header must match `Host` when sent by a browser) and payload size limits.

| Method | Path | Description |
|---|---|---|
| `GET` | `/` | Main Web Portal UI (or WiFi setup page in AP mode). |
| `GET` | `/dashboard` | Always serves the full dashboard UI (even in AP mode). |
| `GET` | `/api/frame` | Returns the current 64×32 matrix as `4096` raw big-endian RGB565 bytes (`application/octet-stream`). Returns `204 No Content` during setup or below 46,000 free bytes. |
| `GET` | `/api/state` | Live telemetry JSON: `fw`, `hostname`, `ip`, `rssi`, `apMode`, `games`, `fetch`, `remote`, `activeKey`, `pinnedKey`, `heap`, `maxAlloc`, `minHeap`, `reset`. |
| `GET` | `/api/games` | Chunked JSON array of all games currently on the board (`key`, `league`, `away`, `home`, `awayScore`, `homeScore`, `awayRank`, `homeRank`, `awayColor`, `homeColor`, `status`, `state`, `fav`, `primetime`, `crunch`, `upset`, `priority`, `broadcast`, `syncDelaySec`, `syncing`). Hide scores while `syncing` is true. Returns `204` while Core 0 TLS is busy or free heap < 55 KB. |
| `GET` | `/api/settings` | Returns the board's persisted `Settings` JSON from memory/NVS. |
| `POST` | `/api/settings` | Updates and persists `Settings` to NVS (max 4096 bytes). Requests a 1.2-second polling pause. Limit 40 favorites and 12 digits per ID. Pass `"persist": false` for live brightness slider previews without flash writes. Returns `{"ok":true,"favs":N}` on success or `500` if NVS verification fails. |
| `POST` | `/api/rotation/next` | Immediately advances the display to the next game in rotation (clears any active pin). |
| `POST` | `/api/pin` | Pins a specific game (`{"key":"2:401234567"}`) or unpins (`{"key":""}`). |
| `POST` | `/api/ota/check` | Queues a firmware check. Known featured games defer installation. |
| `GET` | `/api/wifi/scan` | Setup network only. Non-blocking WiFi scan. Returns `202 {"scanning":true}` while scanning or `200 {"scanning":false,"networks":[...]}`. Pass `?fresh=1` to force a new scan. |
| `POST` | `/api/wifi/profiles` | Station mode. Send `{}` to list saved network names and the current SSID. Passwords stay on the board. |
| `POST` | `/api/wifi/forget` | Station mode. Send `{"ssid":"..."}` to forget an inactive network. |
| `POST` | `/api/wifi/save` | Setup network only. Stages WiFi credentials (`{"ssid":"...","pass":"..."}`) to NVS and reboots onto the network (`pass` must be 8–63 chars or empty for open networks). |

### Local dashboard and diagnostics

The dashboard uses plain HTTP on a trusted LAN. All POST endpoints enforce same-origin CSRF checks (`Origin` matches `Host`) and payload size limits.

The board stores up to eight distinct SSIDs. A successful connection commits a staged password. A failed trial falls back to saved networks.

POST /api/wifi/setup to reboot into the password-protected setup network. WiFi scanning and password submission are available only in setup mode. Never send WiFi passwords through the station dashboard.

State includes target, uptimeSec, ready, mode, fetchAgeSec and sweepAgeSec. A negative age indicates no successful sample yet. The first age includes live focus polls. The second tracks successful primary board requests. Cached games do not reset these ages.

### Example `Settings` JSON (`GET` / `POST /api/settings`)

```json
{
  "brightness": 160,
  "rotationSec": 7,
  "maxGames": 32,
  "collegeScope": 1,
  "prefConfMask": 0,
  "quietHoursEnabled": false,
  "quietStart": "22:30",
  "quietEnd": "06:30",
  "dimModeEnabled": false,
  "dimStart": "21:00",
  "dimEnd": "07:00",
  "dimBrightness": 35,
  "hostname": "scoreboard",
  "tz": "CST6CDT,M3.2.0,M11.1.0",
  "autoRemoteSync": true,
  "broadcastSync": {
    "mode": "auto",
    "seconds": 15,
    "rules": [["ESPN+", "wcbb", 15], ["ESPN+", "cbb", 15], ["ESPN+", "*", 10]]
  },
  "leagues": {
    "nfl": true,
    "cfb": true,
    "cbb": true,
    "wcbb": true,
    "wnba": true,
    "mlb": false,
    "nba": false,
    "nhl": false
  },
  "leagueOrder": ["nfl", "cfb", "cbb", "wcbb", "wnba", "mlb", "nba", "nhl"],
  "favorites": [
    {"l": "cfb", "id": "66", "abbr": "ISU"},
    {"l": "cbb", "id": "2460", "abbr": "UNI"}
  ]
}
```

- `collegeScope`: `1` = Power 4/5 + Top 25 + Favorites, `0` = Top 25 + Favorites only.
- `prefConfMask`: bitmask (`1` = Big 12, `2` = Big Ten, `4` = SEC, `8` = ACC, `16` = Big East) to sort preferred conferences to the front of college slates.
