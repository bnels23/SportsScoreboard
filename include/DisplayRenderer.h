#pragma once
#include "Config.h"
#include "FrameBuffer.h"

class DisplayRenderer {
 public:
  FrameBuffer& fb;
  explicit DisplayRenderer(FrameBuffer& f) : fb(f) {}

  static uint32_t hsv(float h, float s, float v) {
    float r, g, b;
    int i = (int)(h * 6);
    float f = h * 6 - i, p = v * (1 - s), q = v * (1 - f * s), t = v * (1 - (1 - f) * s);
    switch (i % 6) {
      case 0: r = v; g = t; b = p; break;
      case 1: r = q; g = v; b = p; break;
      case 2: r = p; g = v; b = t; break;
      case 3: r = p; g = q; b = v; break;
      case 4: r = t; g = p; b = v; break;
      default: r = v; g = p; b = q; break;
    }
    return ((uint32_t)(r * 255) << 16) | ((uint32_t)(g * 255) << 8) | (uint32_t)(b * 255);
  }

  static uint32_t dim(uint32_t c, float k) {
    return ((uint32_t)(((c >> 16) & 255) * k) << 16) | ((uint32_t)(((c >> 8) & 255) * k) << 8) |
           (uint32_t)((c & 255) * k);
  }

  // Team-color wave (ISU red / gold / UNI purple / Fever red) sweeping across the panel.
  void splash(uint32_t ms, float level = 1.0f) {
    static const uint32_t pal[5] = {0xFF2233, 0xFFD000, 0xAA44FF, 0xFFD000, 0xFF2A3C};
    fb.clear();
    float t = ms / 600.0f;
    for (int x = 0; x < MATRIX_W; x++) {
      for (int y = 0; y < MATRIX_H; y++) {
        float ph = x * 0.09f + y * 0.05f - t;
        float w = 0.5f + 0.5f * sinf(ph * 2.0f);
        float idx = fmodf(ph * 0.6f + 100.0f, 5.0f);
        uint32_t a = pal[(int)idx % 5], b = pal[((int)idx + 1) % 5];
        float f = idx - (int)idx;
        auto mix = [&](int sh) { return (int)(((a >> sh) & 255) * (1 - f) + ((b >> sh) & 255) * f); };
        uint32_t c = ((uint32_t)mix(16) << 16) | ((uint32_t)mix(8) << 8) | (uint32_t)mix(0);
        fb.set(x, y, dim(c, (0.25f + 0.75f * w) * level));
      }
    }
  }

  void centered(int y, const String& s, uint32_t c) {
    int w = FrameBuffer::width5x7(s);
    fb.text5x7(max(0, (MATRIX_W - w) / 2), y, s, c);
  }

  void message(const String& l1, const String& l2 = "", const String& l3 = "", uint32_t c = 0xFFFFFF) {
    fb.clear();
    centered(3, l1, c);
    if (l2.length()) centered(13, l2, 0xFFD000);
    if (l3.length()) centered(23, l3, 0x44DDFF);
  }

  void blank() { fb.clear(); }

  void drawTeamRow(int y, const String& abbr, uint32_t color, int rank, int score, bool showScore, bool poss,
                   uint32_t scoreColor) {
    int x = 1;
    if (rank > 0 && rank <= 25) x += fb.rank3x5(x, y + 1, rank, 0x9A9A9A) + 2;
    fb.text5x7(x, y, abbr, color);
    if (showScore) {
      String sc = String(score);
      int w = FrameBuffer::width5x7(sc);
      fb.text5x7(MATRIX_W - 1 - w, y, sc, scoreColor);
      if (poss) fb.rect(MATRIX_W - 1 - w - 4, y + 2, 2, 2, 0xFFDD00);
    }
  }

  void drawGame(const GameInfo& g, uint32_t nowMs, uint32_t slotElapsed) {
    fb.clear();
    bool showScore = g.state != GS_PRE;
    uint32_t awayCol = 0xFFFFFF, homeCol = 0xFFFFFF;
    if (g.state == GS_FINAL) {
      if (g.awayScore < g.homeScore) awayCol = 0x808080;
      if (g.homeScore < g.awayScore) homeCol = 0x808080;
    }
    bool flash = g.lastScoreChangeMs && (nowMs - g.lastScoreChangeMs) < 3000 && g.state != GS_FINAL;
    bool pulse = ((nowMs / 250) % 2) == 0;
    if (flash && g.scoredSide == 1) awayCol = pulse ? 0xFFD000 : 0xFFFFFF;
    if (flash && g.scoredSide == 2) homeCol = pulse ? 0xFFD000 : 0xFFFFFF;
    drawTeamRow(2, g.awayAbbr, g.awayColor, g.awayRank, g.awayScore, showScore, g.possessionSide == 1, awayCol);
    drawTeamRow(12, g.homeAbbr, g.homeColor, g.homeRank, g.homeScore, showScore, g.possessionSide == 2, homeCol);
    fb.hline(1, MATRIX_W - 2, 21, 0x2255AA);

    uint32_t sc = 0x44DDFF;
    if (g.state == GS_FINAL) sc = 0x33FF66;
    else if (g.state == GS_LIVE) sc = 0xFFAA22;
    else if (g.state == GS_BREAK) sc = 0xFFEE33;
    String txt = g.statusText;
    if (g.state != GS_PRE || g.broadcast.length() || true) {
      if ((slotElapsed / 2500) % 2 == 1) {
        txt = String(leagueInfo(g.league).tag);
        if (g.broadcast.length()) txt += " " + g.broadcast;
        sc = 0xAAAAAA;
      }
    }
    if (txt.length() > 10) txt = txt.substring(0, 10);
    centered(24, txt, sc);
  }
};
