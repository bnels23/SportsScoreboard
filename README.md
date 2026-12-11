# Sports Scoreboard (ESP32 + 64x32 HUB75)

Simple text scoreboard: team abbreviations, scores, and status (LIVE clock / FINAL / start time).
Leagues: NFL, CFB, MBB, WBB, WNBA (MLB/NBA/NHL optional). Favorites: ISU, UNI, IOWA, Indiana Fever.

## Test tonight (no panel needed)
1. Plug in the ESP32 with a **data** USB cable.
2. `python -m platformio run -e esp32_sim -t upload`
3. `python simulator/matrix_sim.py` - popup LED simulator fed over USB serial (`--port COMx` to force).
4. First boot shows `SETUP WIFI`: join the `Scoreboard-Setup` WiFi on your phone using the 8-character password shown on the display, open http://192.168.4.1, and pick the network.
5. Then browse to http://scoreboard.local (or the IP shown on boot) from your phone or computer on the same WiFi network to view the live LED matrix output and edit settings.
   `python simulator/matrix_sim.py --host <ip>` also works over WiFi.

## Behavior
- Live favorite games (e.g. ISU, UNI, IOWA, Fever) and live Primetime NFL games (TNF, SNF, MNF, standalone national windows) dominate the display (~75-85%+ of screen time when other games are live, 100% when alone).
- While featured games are on a break/halftime, the board checks other live games (or top recent finals during halftime if nothing else is live).
- When any non-featured games are live (no favorite or primetime NFL live), only live games rotate—no pregame/final clutter.
- When no games are live: recent finals (24h), today's games, and each favorite's next game rotate in priority order.
- College favorites automatically pull from their conference scoreboard so non-Top-25 live games (such as UNI WBB/MBB/CFB) stay live even when ESPN's default scoreboard omits them.
- Hold BOOT 5s to reset WiFi.

## Remote updates
See [docs/WIRING_WAVESHARE_64x32.md](docs/WIRING_WAVESHARE_64x32.md). `remote/config.json` (bump `configVersion`) and
GitHub Releases firmware, checked on boot and every 6h.
