// Input supplied by test_team_colors.py. Exercise the real firmware offline.
#include <cassert>
#include <iomanip>
#include <iostream>
#include "DisplayRenderer.h"
#include "TeamColors.h"

int main() {
  FrameBuffer frame;
  DisplayRenderer display(frame);
  unsigned league;
  std::string id, abbr, primary, secondary;
  while (std::cin >> league >> id >> std::quoted(abbr) >> primary >> secondary) {
    GameInfo g;
    g.league = static_cast<LeagueId>(league);
    auto* raw = TeamColors::lookup(g.league, id.c_str());
    auto pair = teamLedColors(g.league, id.c_str(), primary.c_str(), secondary.c_str());
    if (raw) {
      auto schedule = teamLedColors(g.league, id.c_str());
      assert(pair.primary == schedule.primary && pair.secondary == schedule.secondary);
    }
    g.awayColor = g.homeColor = pair.primary;
    g.awaySecondary = g.homeSecondary = pair.secondary;
    copyStr(g.awayAbbr, sizeof(g.awayAbbr), abbr.c_str());
    copyStr(g.homeAbbr, sizeof(g.homeAbbr), abbr.c_str());
    g.awayScore = 61;
    g.homeScore = 95;
    uint8_t pixels[MATRIX_W * MATRIX_H * 2];
    auto pixel = [&](int x, int y) {
      int i = 2 * (y * MATRIX_W + x);
      return (pixels[i] << 8) | pixels[i+1];
    };
    int p = 0, a = 0, label = 0;
    for (auto state : {GS_PRE, GS_LIVE, GS_BREAK, GS_FINAL}) {
      g.state = state;
      display.drawGame(g, 10000, 2000);
      frame.toRgb565(pixels);
      if (state == GS_PRE) {
        p = pixel(0, 1);
        a = pixel(2, 1);
        assert(p && a && p != a);
      }
      for (int top : {1, 11}) {
        int letters = 0;
        for (int y = top; y < top + 7; ++y) {
          for (int x = 0; x < 6; ++x)
            assert(pixel(x,y) == (x < 2 ? p : x < 4 ? a : 0));
          for (int x = 6; x < 40; ++x) {
            if (!pixel(x,y)) continue;
            if (!label) label = pixel(x,y);
            assert(pixel(x,y) == label);
            ++letters;
          }
        }
        assert(letters > 0);
      }
    }
    printf("%06X %06X %06X %06X %04X %04X %04X\n", raw ? raw->primary : 0,
           raw ? raw->secondary : 0, pair.primary, pair.secondary, p, a, label);
  }
  return std::cin.eof() ? 0 : 1;
}
