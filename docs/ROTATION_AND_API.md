# Game Rotation Rules & Web Portal REST API

## Game Rotation Priority Rules

`RotationEngine` (`include/RotationEngine.h`) evaluates the scores on every frame. **While any game is underway, only games in progress appear in automatic rotation.** Halftime, breaks and delays count as in progress. If just one game is underway, it stays on screen. The Games list still shows upcoming games and finals for browsing and manual pinning.

**Time per game** sets the normal display interval, including when only two or three regular live games are rotating. Small idle schedules and featured breaks can hold games longer. Pins, featured games, fresh finals and late-game peeks follow the special rules below.

### Startup and refreshes

The first poll starts tracking live games. The board displays **LOADING SCORES** while the full sweep checks favorites and conference schedules. If the sweep fails and the first poll found games, rotation starts with the available scores. A successful retry keeps the current game and its timer.

Scheduled games become eligible when ESPN reports live play. The board keeps checking league and conference schedules near game time. A game leaves live rotation when its final status reaches the display, after any broadcast delay. The first live start and the last finish each start a new pass so time spent on a schedule card never counts against that game's first live turn.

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
  - **PGA Tour** includes majors and the featured tournaments below.

### PGA Tour

Enable **Leagues → PGA Tour → Save all**. The setting defaults to off. Older saved orders keep their existing sequence and append PGA Tour. The Games list supports pinning a tournament, and team favorites stay separate.

The board uses the first three players in ESPN leaderboard order. **TOT** is the tournament total and **THRU** counts holes completed this round, including starts on the back nine. `E` means even par, `F` means finished and `-` means no posted hole yet. Tied totals stay visible without inferred ranks. Long names shorten to fit. A header of `BR`, `PO` or `F` indicates a break, playoff or final. The Ryder and Presidents Cups show the two teams' match points.

The firmware assigns priority by tournament name in [Golf.h](../include/Golf.h). Example times assume a seven-second rotation and one tournament alongside ordinary live games.

| Tier | Events | Time on screen |
|---|---|---|
| Major | Masters Tournament, PGA Championship, U.S. Open, The Open | 28 seconds |
| Featured | The Players, recognized Signature Events, FedExCup Playoffs, Ryder Cup and Presidents Cup | 21 seconds |
| Regular | Other tournaments, including opposite-field events | Normal live rotation |

With a live favorite, a major shares time evenly and a featured tournament gets shorter checks. When golf is the only featured event, ordinary live games still get turns throughout the day. A pin takes precedence. New sponsor names may require updating the name list.

The board requests ESPN's PGA scoreboard for today through tomorrow in one sweep. It reuses a live result for at least 45 seconds and skips the fast team-game endpoint even when pinned. The actual interval depends on the rest of the schedule and network conditions. A quiet week can return an empty board.

### Mode 1: Solo Featured Live Game
- A solo featured team game stays locked on screen during active play and timeouts, subject to the thriller peek below.
- A visible game entering a break gets a fresh display interval. If the feed advances directly to the next quarter at its full starting clock, the board shows the latest score with **END Q1**, **HALF** or **END Q3**. This requires a previous observation of the preceding quarter. The live clock returns as soon as the clock moves or football play data shows that play has resumed.
- During a break, the board checks up to three other live games before returning to the featured game. If none are live, the featured game stays on screen.
- **Final-2-Minute Thriller Peek:** If another live game is in the **final 2:00 of regulation or OT** and within **1 possession** (≤7 pts football, ≤3 pts basketball, ≤1 goal hockey), the board briefly peeks at it (~6s) unless the featured game itself is in crunch time.

### Mode 2: Multiple Featured Live Games
- Two favorites, or a favorite and a primetime or playoff NFL game, share time evenly during active play. An off-screen score can bring a featured game forward after six seconds on the current game. With three or more cards, this applies only to featured games still waiting for a turn in the current pass.
- **Favorite + Other Marquee (e.g., Top-25 vs. Top-25):** Favorite dominates (**~75–80%**) with periodic quick checks to the marquee game.
- **Multiple Non-Favorite Marquee Games:** Alternate evenly with extra dwell for **Crunch Time** and **Upset Alert** games, preferring active play over paused/break games.

### Mode 3: Regular Live Games Only (No Featured Game Live)
- All regular games in progress rotate in priority order. Close finishes and upset alerts move up, and late blowouts move down. **Next game** stays within the live rotation. Upcoming games and finals wait for idle rotation, including favorites.

### Mode 4: Idle (No Live Games) — 4-Tier Date-Aware Single Pass
Runs one clean pass in priority order without repetitive favorite heartbeats:
1. **Tier 1:** Favorite teams — recent finals & playing today.
2. **Tier 2:** Other enabled leagues — recent finals & playing today (ordered by your **League Order**).
3. **Tier 3:** Favorite teams — upcoming later this week (soonest first).
4. **Tier 4:** Other enabled leagues — upcoming tomorrow / later this week (soonest first, League Order tiebreaker; shown when today's slate isn't already busy).

### Previous-Day Final Clearing & Fresh Finals
- A newly finished favorite or featured game can take priority for the first 45 seconds after its final is released, only while no games are live. A new live game interrupts that hold.
- Previous-day finals can appear in idle rotation until today's games start. Once there are finals from today, older finals stay out of the idle rotation.

---

## Broadcast sync

Open **Settings → Broadcast sync**. Automatic uses the first station ESPN lists for each game, including unpinned games. ESPN+ college basketball starts at 15 seconds and other ESPN+ games at 10 seconds. Unmatched games have no added delay. These are tunable estimates because the board cannot measure the latency of the TV or streaming device.

Use **−** or **+** to adjust one second at a time. Tap a station to edit its sport, station or delay, or to remove the rule. **Add rule** accepts any of the nine leagues and a station, including **Any station**. Specific station and sport pairs take priority over station defaults, then sport defaults, then a rule for all games. A zero-second rule overrides broader rules. The order of the list has no effect. **Custom** sets a single delay for every game. **Off** releases any waiting updates immediately when saved. Both retain the automatic rules. Use **Save all** to apply changes or **Undo all** to discard them.

The board delays score, status, clock, possession, score flashes and the live-to-final transition together. The Games list uses the same public scores. A new live game shows **SYNCING** until the first delayed update is ready. Increasing the delay holds the current score until the next eligible update. Decreasing it can skip forward. Games first discovered as completed show their final score immediately.

The local `broadcastSync` setting contains `mode` (`auto`, `custom` or `off`), `seconds` for Custom and up to 20 unique `[station, sport, seconds]` rules. Delays are whole seconds from 0 to 60. Use the normalized `broadcast` code from the games endpoint and the settings league key, or `*` to match any. Omit the entire setting to keep existing values. New boards and older saved settings start on Automatic.

## Web Portal REST API

In `GET /api/games`, a record with `"league":"PGA"` has `tournament`, `tier` (`major`, `featured` or `regular`), `round` and `leaders` in place of team fields. Each leader has a name and two display strings such as `{"name":"Scheffler","score":"-14","thru":"15"}`. The list is empty before play or while syncing. The event key, status, state, priority, broadcast and sync fields work as for other leagues.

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
    "nhl": false,
    "pga": false
  },
  "leagueOrder": ["nfl", "cfb", "cbb", "wcbb", "wnba", "mlb", "nba", "nhl", "pga"],
  "favorites": [
    {"l": "cfb", "id": "66", "abbr": "ISU"},
    {"l": "cbb", "id": "2460", "abbr": "UNI"}
  ]
}
```

- `collegeScope`: `1` = Power 4/5 + Top 25 + Favorites, `0` = Top 25 + Favorites only.
- `prefConfMask`: bitmask (`1` = Big 12, `2` = Big Ten, `4` = SEC, `8` = ACC, `16` = Big East) to sort preferred conferences to the front of college slates.
