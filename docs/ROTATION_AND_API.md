# Game Rotation Rules & Web Portal REST API

## Game Rotation Priority Rules

`RotationEngine` evaluates the public, broadcast-delayed scores on every frame. Playing favorites and opted-in NFL night games get first priority, followed by marquee games, spotlight games and the regular rotation. **When all remaining team games are at intermission and nothing else is playing, the board recaps the day's results.** A manual pin always wins.

With six or more games in progress and play still underway, the board saves space by dropping old finals and schedules. When play thins out or every game is on break, full refreshes bring back eligible results and starts. **Max games** limits how many games are on the board at once. During intermissions the board can cycle through more results over successive refreshes. Live games, pins and newly finished scores take precedence over older results.

**Time per game** sets the normal display interval. Small 2–3 game live rotations (21s for 2 games, 14s for 3 games at the 7s default), primary live games cycling alongside mid-major filler, small idle schedules, featured games, and fresh finals hold longer. Pins, featured games, fresh finals and late-game peeks follow the special rules below.

### Startup and refreshes

The animated **SPORTS BOARD** splash stays on screen only until the first live game or initial schedule arrives (typically under 10 seconds). Live games discovered at startup show their live score right away so boot never waits out the broadcast delay, and all subsequent live updates follow your configured Broadcast Sync delay. The first game gets its full turn starting when it appears. If today has no games across enabled leagues, the board shows the idle clock immediately while background discovery checks yesterday's finals and upcoming schedules.

To keep cold boots fast, the board caches the last connected Wi-Fi channel/BSSID and college favorites' conference IDs in NVS, mounts LittleFS only for legacy migration, and wakes the network task as soon as SNTP sets the clock. It reuses one HTTP/1.1 keep-alive TLS session across ESPN requests and checks favorites in league order first, including every favorite college conference. Each playing favorite joins the rotation as soon as its scoreboard is verified. NFL primetime games can join this group if you enable that option.

In December and January the board first checks a date-filtered FBS scoreboard if college football and its game priority boost are enabled. It includes yesterday before 5 a.m. A live CFP matchup can appear before college team lookups finish. A playing favorite takes priority as soon as it is known.

If no favorite is playing, the initial pass immediately checks the remaining enabled leagues' lightweight today scoreboards (pro leagues, date-filtered CFB, and Top-25/featured CBB/WCBB) over the same keep-alive TLS session. Live and intermission team games start as soon as favorite checks finish, and idle today schedules (or the idle clock when today is empty) dismiss the splash right after Pass 1. Pass 2 then runs silently in the background, reusing Pass 1's pro caches while upgrading college basketball to full D1 (`groups=50`), loading the full weekly/bowl CFB schedule, and checking yesterday's finals and tomorrow's games as needed.

The board tracks each league's next start even when there is no room for a schedule card. Scheduled games enter live rotation when ESPN reports play. The first live start and the last finish each start a new pass so time spent on a schedule card never counts against that game's first live turn.

The board remembers which games it has shown in the current pass by event key. When priorities change, it skips those games until the pass finishes. If the current game leaves the rotation, the board picks the first eligible game it hasn't shown yet. Changing favorites or league order intentionally starts a new pass.

### Case 0: Manual Pin Override
- If a game is pinned from the Web Portal (`POST /api/pin`), it stays locked on screen until unpinned, manually skipped (`Next game`), or the game leaves the board.

### Game priority

Open **Settings → Leagues → Game priority**. Live favorites get the first group. **Include NFL primetime** lets NFL night games join that group and defaults to off. The board uses scheduled kickoff from 23:00 through 03:59 UTC to identify NFL night games. A daytime playoff or holiday broadcast cannot share favorite time.

**After favorites** controls extra time for each league. Clearing a checkbox keeps that sport in the ordinary rotation, disables close-finish peeks for that league and leaves its favorite teams, rankings and coverage intact. These options start enabled and are saved separately from league order and coverage. The following matchups qualify for extra time when enabled.

  - **NFL** includes primetime and playoffs.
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

Golf waits while a favorite is playing. When golf is the only featured event, ordinary live games still get turns throughout the day. Between rounds, the leaderboard joins the idle schedule if no team games are underway. A pin takes precedence. New sponsor names may require updating the name list.

The board requests ESPN's PGA scoreboard for today through tomorrow in one sweep. It reuses a live result for at least 45 seconds and skips the fast team-game endpoint even when pinned. The actual interval depends on the rest of the schedule and network conditions. A quiet week can return an empty board.

### Halftime and end of period

- With no active play, the board shows each paused game and then about a minute of results between checks at halftime, during NHL intermissions and during reported delays. Each card uses **Time per game**. That's up to eight results at the seven-second default, twenty at three seconds, and a minimum group size of three when enough results are available. If any game is on a short quarter or inning break, the board checks back after three cards.
- Finals come first, with favorites followed by other results in **League Order**. Remaining starts follow the finals. Only games in the current scoreboard day qualify, from 5 a.m. local time until 5 a.m. the next morning. This keeps the evening's results available past midnight. If there are no qualifying cards, the board stays with the break scores.
- With fourteen finals and only Celtics–Jazz at halftime, the default sequence is **HALF → finals 1–8 → HALF → finals 9–14 → HALF**. Check-ins, feed reordering, pins, **Next game** and separate breaks preserve progress. Once all available results have had a turn, the board favors the least recently shown scores.
- On busy days, refreshes give unseen results room as earlier scores finish their turns. The number available depends on enabled leagues, college coverage, what ESPN reports and how quickly the board can refresh. At three or four seconds per game, the board can start the next sweep after 15 seconds when more results are waiting.
- The recap ends on the first display frame with released action. An ordinary game alone at intermission gets a restart check about every six seconds. Featured games keep the usual fast polling schedule. Network and feed latency and your broadcast delay still apply.
- When a favorite takes a break, only the other playing favorites rotate. A lone playing favorite stays on screen even if another sport has a marquee matchup or a close finish.
- Once the last playing favorite goes final or takes a break, all other active games get turns in priority order. The board continues checking the favorites and returns when play resumes.
- If ESPN omits a basketball intermission, the board waits for fresh updates showing an exact zero clock with the same score and last play for at least 12 seconds. It then shows **HALF** or the quarter-end label and applies the usual broadcast delay. This fallback excludes the final regulation period and overtime.
- If the feed jumps to a new quarter at its full starting clock, the board keeps the updated score and labels it **END Q1**, **HALF** or **END Q3** until the clock moves or play data confirms a restart. This requires a previous observation of the preceding quarter.

### Timeouts and commercial breaks

- A stopped favorite yields to other playing favorites first. When a whole priority group is stopped, the board cycles through fresh live scores in priority order at **Time per game**. A lone favorite stays visible during a short timeout. A non-favorite featured game with no other live alternative can yield to the day's finals and remaining starts. An unchanged clock alone never starts a recap.
- The board follows explicit timeout and TV break signals in all eight team leagues. Short and regular basketball calls need a second report within six seconds. NHL icing and ordinary stoppages are ignored. MLB inning breaks and PGA round breaks or suspensions also yield to active games.
- NFL and college football include official timeouts, two-minute warnings, field goals, safeties and completed touchdown conversions. A six-point touchdown stays on screen for the try. Following a punt, turnover or new first down, a change of possession and at least six seconds of unchanged play suggest a commercial. ESPN can miss calls and does not report the actual television ad schedule.
- The three-second scoring flash finishes before a switch. A clock change, score change or new live play brings the game back as soon as the update reaches the display. Broadcast delay applies in both directions. Basketball substitutions allow up to four seconds for play to resume.
- Timeout rotation uses the existing four fast polling slots. It ends after at most five minutes for football or four minutes for other team sports. Losing a slot or going 15 seconds without a successful fast poll brings back the last public score. Timeout games stay live for quiet hours and update protection.

### Mode 1: Live favorites
One playing favorite stays on screen outside the breaks described above. When two or more favorites are playing, they take equal turns at three times **Time per game**, with a minimum of 18 seconds and a maximum of 30 seconds. At the seven-second default, two favorites alternate every 21 seconds. A score change or a stopped clock alone cannot cut a turn short. Opted-in NFL night games get the same time when sharing this rotation. **Next game** stays within the group.

### Mode 2: Marquee & Spotlight Live Games
When the favorites group is empty, enabled **Marquee** games take primary focus (CFP/Top-25 bowls, NFL primetime & playoffs, Top-25 vs. Top-25 basketball & March Madness, pro playoffs, PGA majors/featured). When neither favorites nor marquee games are playing, enabled **Spotlight** games take primary focus (**CFB bowl/postseason games**, regular-season nationally televised ranked CFB, regular-season NFL games, and linear-TV postseason college basketball). Multiple games in the active tier share time evenly (21–30s with live score-change snaps). A game within one possession in the final two minutes or overtime can get a six-second peek if the focused game is outside crunch time. During timeouts, quarter breaks, and halftime, focused games hand off to other live games — and if fewer than 6 other live games are underway, they also cycle through today's primary upcoming games until play resumes.

### Mode 3: Regular live games
- Active games lead each pass. Close finishes and upset alerts move up, and late blowouts move down. Ordinary games on break or in confirmed timeouts still get a turn at **Time per game**. With two or three games in rotation, the playing games get 3× or 2× the normal time, capped at 30 seconds. Earlier finals wait until play stops.
- With Power 4/5 + Top 25 coverage, favorites, ranked teams, power conferences and linear national TV games make up the primary college schedule. ESPN+ alone does not qualify. Other college games can fill out a sparse live rotation to six games. The primary games get longer turns when there are only one to three of them. If the only live games are fewer than six mid-majors, the board also shows the primary upcoming schedule.

### Mode 4: Idle (No Live Games) — 4-Tier Date-Aware Single Pass
Runs one clean pass in priority order without repetitive favorite heartbeats:
1. **Tier 1:** Favorite teams — recent finals & playing today.
2. **Tier 2:** Other enabled leagues — recent finals & playing today (ordered by your **League Order**).
3. **Tier 3:** Favorite teams — upcoming later this week (soonest first).
4. **Tier 4:** Other enabled leagues — upcoming tomorrow / later this week (soonest first, League Order tiebreaker; shown when today's slate isn't already busy).

### Previous-Day Final Clearing & Fresh Finals
- A newly finished game gets one flashing **FINAL** turn after broadcast sync. The winning score, caret and stripes pulse for five seconds. Favorites and featured games normally stay for 15 seconds while other games are underway or 45 seconds when idle. Ordinary games normally get 10 seconds or 15 seconds if last to finish. Later recaps show the result steadily at **Time per game**.
- Previous-day finals can appear in idle rotation until today's games start. Once there are finals from today, older finals stay out of the idle rotation.

---

## Broadcast sync

Open **Settings → Broadcast sync → Custom → All games**. The default delay is **20 seconds** from the time the board receives a live update, even if ESPN lists no station. Increase it if the board scores before your TV. Reduce it if the board falls behind.

**Automatic** uses the first station ESPN lists for each game, including unpinned games. ESPN+ college basketball starts at 15 seconds and other ESPN+ games at 10 seconds. Unmatched games have no added delay in this mode.

Use **−** or **+** to adjust one second at a time. Tap a station to edit its sport, station or delay, or to remove the rule. **Add rule** accepts any of the nine leagues and a station, including **Any station**. Specific station and sport pairs take priority over station defaults, then sport defaults, then a rule for all games. A zero-second rule overrides broader rules. The order of the list has no effect. **Custom** sets a single delay for every game. **Off** releases any waiting updates immediately when saved. Both retain the automatic rules. Use **Save all** to apply changes or **Undo all** to discard them.

The board delays score, status, clock, possession, score flashes and the live-to-final transition together. The Games list uses the same public scores. Live games already underway at boot display their initial live score right away so startup stays fast, and every subsequent update follows the configured broadcast delay. Games that tip off or join after startup show **SYNCING** until their first delayed update is ready. Increasing the delay holds the current score until the next eligible update. Decreasing it can skip forward. Games first discovered as completed show their final score immediately.

The local `broadcastSync` setting contains `mode` (`auto`, `custom` or `off`), `seconds` for Custom and up to 20 unique `[station, sport, seconds]` rules. Delays are whole seconds from 0 to 60. Use the normalized `broadcast` code from the games endpoint and the settings league key, or `*` to match any. Omit the entire setting to keep existing values.

On upgrade, boards with no saved delay, the old Automatic preset or Custom at 15 seconds with the original three rules move to Custom at 20 seconds. Off, edited rules and other delay values are preserved. You can save any previous setting again after updating.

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
| `POST` | `/api/ota/check` | Checks for a release without installing it. Read `otaBusy`, `otaVersion` and `remote` from `/api/state`. |
| `POST` | `/api/ota/install` | Queues the offered version with `{"version":"1.6.11"}`, even during a live game or with automatic updates off. A busy board or stale choice returns 409. The board rechecks the version before flashing. |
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
  "gamePriority": {
    "shareNfl": false,
    "boost": {"nfl": true, "cfb": true, "cbb": true, "wcbb": true, "wnba": true, "mlb": true, "nba": true, "nhl": true, "pga": true}
  },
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

- `gamePriority` accepts partial boolean settings. For example, `{"gamePriority":{"boost":{"wcbb":false}}}` disables WBB highlights and preserves every other selection. The Games API's `primetime` field describes the matchup independently of these settings.
- `collegeScope`: `1` = Power 4/5 + Top 25 + Favorites + linear national TV (with live-only non-Power-4/5 D1/FBS backfill up to 6 live games when live coverage is sparse), `0` = Top 25 + Favorites + linear national TV only.
- `prefConfMask`: bitmask (`1` = Big 12, `2` = Big Ten, `4` = SEC, `8` = ACC, `16` = Big East) to sort preferred conferences to the front of college slates.
