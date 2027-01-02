# Scoreboard team color audit

Checked December 29, 2026 against the project catalog and the ESPN team directories for all eight leagues.

**January 1, 2027 update.** The board now renders black and fallback stripes as near-black (`#282828`, RGB565 `0x2945`). The comparison below records the original charcoal setting. The new setting changes only the secondary stripe in 309 of the 1,630 entries, including the nine neutral fallbacks.

## What changed

Illinois already had the current Illini Orange in the feed. The losing row reduced its stripe to 48% and its letters to 62%, making it look brown. Both now retain full orange. Notre Dame’s feed used `#062340` and the old brightness adjustment turned it into `#278EF5`. The new lookup uses the athletics guide’s `#0C2340` and keeps blue, green and red in the same proportions when adjusting brightness.

| Team | Reference pair | LED stripes | LED lettering |
| --- | --- | --- | --- |
| Illinois | FF5F05 / 13294B | FF5F05 / 1E4278 | FF5F05 |
| Notre Dame | 0C2340 / C99700 | 174278 / C99700 | 1F58A0 |
| Iowa | FFCD00 / 000000 | FFCD00 / 404040 | FFCD00 |
| Iowa State | C8102E / F1BE48 | C8102E / F1BE48 | C8102E |
| Northern Iowa | 500778 / FFB500 | 500778 / FFB500 | 6B09A0 |

These are RGB888 values before overall panel brightness and RGB565 mirror encoding. See the [first-party references](official-references.md). Black is charcoal on the board. If black comes first, the lighter color carries the abbreviation and the first stripe. Dark stripes have a minimum peak channel of 120. The narrower letter strokes have a minimum peak of 160. The renderer scales the channels together with integer rounding. The portal uses higher-contrast text tints for lists and the device frame for its matrix preview.

## Coverage

Each league and team ID counts once. A school playing three sports has three rows. The comparison runs the previous two-stripe resolver and the revised resolver on the same directory inputs, before any scoring pulse or final-state dimming.

| League | In catalog | Incomplete feed pair | Changed primary | Changed secondary | Changed either |
| --- | ---: | ---: | ---: | ---: | ---: |
| NFL | 32 | 0 | 30 | 16 | 30 |
| College football | 500 | 219 | 493 | 403 | 497 |
| Men’s college basketball | 365 | 30 | 353 | 291 | 360 |
| Women’s college basketball | 363 | 30 | 351 | 289 | 358 |
| WNBA | 14 | 0 | 14 | 9 | 14 |
| MLB | 30 | 0 | 28 | 20 | 28 |
| NBA | 30 | 0 | 29 | 19 | 29 |
| NHL | 32 | 0 | 32 | 21 | 32 |
| **Total** | **1,366** | **279** | **1,330** | **1,068** | **1,348** |

Five additional catalog entries supplied two identical colors. Changes include small RGB differences, ordering, replacing incomplete data and removing aggressive hue and brightness adjustments. Scheduled events can omit both colors even when the directory has them. Tampa Bay at Minnesota was one such case on the prototype.

**Replay correction.** The first desktop comparison miscalculated some old colors due to excess floating-point precision. Two builds using single-precision arithmetic agreed on all 1,630 pairs. The corrected counts above exclude the San Francisco Giants from the changed teams. The installed firmware and its captured pixels are unchanged.

The [directory snapshot](espn.csv) has 1,630 rows. The [reviewed palette](palette.csv) has 994 distinct league or school keys covering all 1,366 catalog rows and 255 additional directory rows. Nine extra football entries have no reliably established pair. Charlotte Saints, Cole College Jaguars, Lindenwood Belleville Lynx, Ohio State Newark Titans, St. Petersburg Glory Eagles, Trinity Bible Lions, University of Mexico, West Memphis Crusaders and Westgate Christian Ravens get a light gray and charcoal fallback if the event also has no usable colors. No fabricated team colors or unrelated abbreviations are used.

## How to interpret the evidence

The snapshot records the two color fields from ESPN’s [site API](https://site.api.espn.com/apis/site/v2/sports/football/college-football/teams?limit=1000) using each league path in [Config.h](../../include/Config.h) and a limit of 1,000. Blank fields mean absent. The team list in the portal is unchanged. The palette records the chosen scoreboard pair in hexadecimal, with print blacks normalized to 000000. For multi-color identities this is a selection of two representative colors. Teams may use different color orders on different uniforms.

| Evidence in palette | Catalog rows | Basis |
| --- | ---: | --- |
| official | 57 | First-party brand pages, athletics site configuration or official team data, including the [WNBA team directory](https://www.wnba.com/teams). Portland’s two dark fields collapse together, so its red accent and black are used. |
| league-logo | 50 | Both selected colors found in the corresponding NBA, NHL or MLB league-hosted vector logo. A logo establishes usage, not official ordering. |
| college | 1,185 | ESPN compared with the named school colors compiled by [Wikipedia contributors](https://en.wikipedia.org/wiki/Module:College_color/data). The reference column gives the underlying citation when available. Those guides were not all independently opened. |
| nflverse+espn | 31 | ESPN and [nflverse team colors](https://github.com/nflverse/nflverse-pbp/blob/master/teams_colors_logos.csv), including a check of ESPN logo colors. |
| pro+espn | 42 | ESPN compared with the [basketball](https://en.wikipedia.org/wiki/Module:Sports_color/basketball), [baseball](https://en.wikipedia.org/wiki/Module:Sports_color/baseball) and [ice hockey](https://en.wikipedia.org/wiki/Module:Sports_color/ice_hockey) data compiled by Wikipedia contributors and the available league artwork. |
| logo | 1 | Virginia Lynchburg had no directory pair. Its two blues were sampled from the ESPN-hosted logo. |

For extra teams, `school` denotes school-site colors without a confirmed athletics specification. The reference compilations are secondary evidence. Wikipedia module data was matched to ESPN IDs, filtered to two colors and reordered where applicable. [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/) applies to the adapted Wikipedia material.

## Prototype verification

The local HUB75 build `1.6.6-colors` passed full application readback verification. The boot selection and saved settings fingerprint were unchanged. The board returned to automatic rotation with 51 games after the temporary game pins were removed. A TLS retry during the rotation test retained the schedule and recovered automatically.

- All 102 team primary fields in the 51-game snapshot matched the palette.
- The board returned 12 frames covering college football, both college basketball leagues, NFL, MLB, NBA and NHL. Both stripes and the lettering matched the expected RGB565 values in all 24 rows. Illinois returned `FAE0` and `1A0F` in both a pregame and a final. Notre Dame returned `120F` and `CCA0` with `1AD4` lettering.
- The 11 comparable pregame and final frames kept the same layout, score or tag area and footer. The live game's clock was free to advance. Seven different games appeared in a minute of unpinned rotation.
- No WNBA game was in the board rotation. The native renderer exercised the WNBA alongside the other seven leagues. All 1,630 directory entries passed all four states on both rows. The core, Wi-Fi profile, event stream, broadcast, simulator and portal checks passed, as did both ESP32 builds. Portal game lists were inspected at 320, 375, 390, 859, 860, 1040 and 1280 pixels.

These pre-release checks used the prototype’s digital output. No optical measurements were taken.

## Reproduce the checks

From the project root, run `python tools/team_colors.py --check` and `python test/test_team_colors.py` with Python 3 and g++ available. An optional file argument writes the team-by-team CSV in an existing directory. The test compiles the production C++ renderer with the host shim, checks the lookup with and without feed colors, and compares both rows, both stripes, letter colors and spacing in pregame, live, break and final frames. It also checks all catalog text tints against the portal’s dark background. These checks verify output against the reviewed snapshot. They cannot detect later changes to a school’s identity.

For a palette correction, edit the source row and citation in [palette.csv](palette.csv), run `python tools/team_colors.py` and repeat the checks. Refresh the directory snapshot deliberately when reviewing new teams or changes to ESPN IDs. Keep the generated [flash table](../../include/TeamPalette.inc) and [portal tints](../../web/colors.json) together.
