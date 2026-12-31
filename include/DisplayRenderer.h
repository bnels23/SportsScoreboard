#pragma once
#include "Config.h"
#include "FrameBuffer.h"
#include "Golf.h"
#include "TeamColors.h"

class DisplayRenderer {
 public:
  FrameBuffer& fb;
  explicit DisplayRenderer(FrameBuffer& f) : fb(f) {}

  static uint32_t dim(uint32_t c, float k) {
    if (k <= 0.0f) return 0;
    if (k >= 1.0f) return c;
    return ((uint32_t)(((c >> 16) & 255) * k) << 16) | ((uint32_t)(((c >> 8) & 255) * k) << 8) |
           (uint32_t)((c & 255) * k);
  }

  static uint32_t blend(uint32_t a, uint32_t b, float t) {
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    int r = (int)(((a >> 16) & 255) * (1.0f - t) + ((b >> 16) & 255) * t);
    int g = (int)(((a >> 8) & 255) * (1.0f - t) + ((b >> 8) & 255) * t);
    int bl = (int)((a & 255) * (1.0f - t) + (b & 255) * t);
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
  }

  void drawDiamond(int cx, int cy, uint32_t c) {
    fb.set(cx, cy - 1, c);
    fb.set(cx - 1, cy, c);
    fb.set(cx, cy, c);
    fb.set(cx + 1, cy, c);
    fb.set(cx, cy + 1, c);
  }

  void drawWinnerCaret(int x, int y, uint32_t c) {
    fb.set(x, y, c);
    fb.set(x, y + 1, c);
    fb.set(x, y + 2, c);
    fb.set(x + 1, y + 1, c);
  }

  // Team-color wave with crisp title reveal and optional IP address along the bottom row.
  void splash(uint32_t ms, float level = 1.0f, const char* ipLabel = nullptr) {
    static const uint32_t pal[5] = {0xFF2233, 0xFFD000, 0xAA44FF, 0xFFD000, 0xFF2A3C};
    fb.clear();
    float t = ms / 620.0f;
    for (int x = 0; x < MATRIX_W; x++) {
      for (int y = 0; y < MATRIX_H; y++) {
        float ph = x * 0.085f + y * 0.055f - t;
        float w = 0.5f + 0.5f * sinf(ph * 1.9f);
        float idx = fmodf(ph * 0.55f, 5.0f);
        if (idx < 0.0f) idx += 5.0f;
        uint32_t a = pal[(int)idx % 5], b = pal[((int)idx + 1) % 5];
        float f = idx - (int)idx;
        uint32_t c = blend(a, b, f);
        float bgScale = (level >= 0.9f && ms > 450) ? 0.52f : 1.0f;
        fb.set(x, y, dim(c, (0.22f + 0.78f * w) * level * bgScale));
      }
    }
    if (level >= 0.9f && ms > 350) {
      float fade = min(1.0f, (ms - 350) / 500.0f);
      bool showIp = ipLabel && ipLabel[0];
      int bandTop = showIp ? 3 : 5;
      int bandBot = showIp ? 30 : 25;
      // Feathered dark band behind title (and IP if present) so lettering pops cleanly on real LEDs.
      for (int y = bandTop; y <= bandBot; y++) {
        float yEdge = (y == bandTop || y == bandBot) ? 0.45f : 1.0f;
        for (int x = 3; x < MATRIX_W - 3; x++) {
          float xEdge = (x == 3 || x == MATRIX_W - 4) ? 0.45f : 1.0f;
          float k = 1.0f - 0.76f * fade * yEdge * xEdge;
          fb.px[y][x][0] = (uint8_t)(fb.px[y][x][0] * k);
          fb.px[y][x][1] = (uint8_t)(fb.px[y][x][1] * k);
          fb.px[y][x][2] = (uint8_t)(fb.px[y][x][2] * k);
        }
      }
      centered(showIp ? 5 : 8, "SPORTS", dim(0xFFFFFF, fade));
      centered(showIp ? 14 : 17, "BOARD", dim(0xFFD000, fade));
      if (showIp) {
        String ipStr(ipLabel);
        int iw = FrameBuffer::width3x5(ipStr);
        fb.text3x5(max(0, (MATRIX_W - iw) / 2), 24, ipStr, dim(0x90D8FF, fade));
      }
    }
  }

  void centered(int y, const String& s, uint32_t c, int spaceW = 3) {
    int w = FrameBuffer::width5x7Prop(s, spaceW);
    fb.text5x7Prop(max(0, (MATRIX_W - w) / 2), y, s, c, spaceW);
  }

  // Graceful off-season / no-games idle clock + date display.
  void drawIdleClock() {
    time_t now = time(nullptr);
    if (now < MIN_VALID_EPOCH) {
      message("NO GAMES", "", "", 0x707070);
      return;
    }
    struct tm t;
    localtime_r(&now, &t);
    static const char* DOW[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    static const char* MON[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    int h12 = t.tm_hour % 12;
    if (h12 == 0) h12 = 12;
    char timeBuf[16], dateBuf[16];
    snprintf(timeBuf, sizeof(timeBuf), "%d:%02d %s", h12, t.tm_min, t.tm_hour >= 12 ? "PM" : "AM");
    snprintf(dateBuf, sizeof(dateBuf), "%s %s %d", DOW[t.tm_wday], MON[t.tm_mon], t.tm_mday);

    fb.clear();
    centered(6, String(timeBuf), 0xF2F6FF, 2);
    for (int x = 6; x <= MATRIX_W - 7; x++) {
      float u = fabsf(((float)x - 31.5f) / 26.0f);
      fb.set(x, 16, blend(0x3B6699, 0x162438, min(1.0f, u)));
    }
    String dStr(dateBuf);
    int sp = FrameBuffer::width5x7Prop(dStr, 3) <= MATRIX_W - 2 ? 3 : 2;
    centered(19, dStr, 0x4CD4FF, sp);
  }

  void message(const String& l1, const String& l2 = "", const String& l3 = "", uint32_t c = 0xFFFFFF) {
    fb.clear();
    uint32_t barCol = (c == 0xFFFFFF) ? 0x2A5288 : dim(c, 0.45f);
    fb.hline(2, MATRIX_W - 3, 1, barCol);
    fb.hline(2, MATRIX_W - 3, MATRIX_H - 2, barCol);
    if (!l2.length() && !l3.length()) {
      centered(12, l1, c);
    } else if (!l3.length()) {
      centered(7, l1, c);
      centered(17, l2, 0xFFD000);
    } else {
      centered(4, l1, c);
      centered(13, l2, 0xFFD000);
      centered(22, l3, 0x4CD4FF);
    }
  }

  void blank() { fb.clear(); }

  void drawTeamRow(int y, String abbr, uint32_t color, uint32_t secondary,
                   int rank, int score, bool showScore, bool poss,
                   bool isWinner, bool isLoser, bool scoreFlash, bool flashPulse, const String& preTag,
                   uint32_t preTagColor, uint32_t scoreColor) {
    // Keep both 2x7 stripes and the name true to the team even after a loss.
    // The score, rank, winner caret and divider carry the final result.
    auto stripeColor = [scoreFlash, flashPulse](uint32_t base) {
      return scoreFlash && flashPulse ? blend(base, 0xFFF4B8, 0.65f) : base;
    };
    fb.rect(0, y, 2, 7, stripeColor(color));
    fb.rect(2, y, 2, 7, stripeColor(secondary));

    int x = 6;
    String sc = showScore ? String(score) : String();
    int sx = MATRIX_W - 1 - FrameBuffer::width5x7(sc);
    // Leave a blank column before the score even for a long ranked abbreviation.
    if (rank > 0 && rank <= 25 &&
        x + FrameBuffer::rank3x5Width(rank) + (rank >= 10 ? 1 : 2) + FrameBuffer::width5x7Prop(abbr) < sx) {
      uint32_t rkCol = isLoser ? 0x646E7D : 0x99A7BC;
      int rw = fb.rank3x5(x, y + 1, rank, rkCol);
      x += rw + (rank >= 10 ? 1 : 2);
    }
    while (abbr.length() && x + FrameBuffer::width5x7Prop(abbr) >= sx)
      abbr = abbr.substring(0, abbr.length()-1);
    int aw = fb.text5x7Prop(x, y, abbr, TeamColors::label(color));
    int labelEnd = x + aw;

    if (showScore) {
      fb.text5x7(sx, y, sc, scoreColor);
      if (poss && sx - 6 > labelEnd) {
        drawDiamond(sx - 4, y + 3, 0xFFCC22);
      } else if (isWinner && sx - 5 > labelEnd) {
        drawWinnerCaret(sx - 4, y + 2, (scoreFlash && flashPulse) ? 0xFFD426 : 0x38EE7C);
      }
    } else if (preTag.length()) {
      String tag = preTag;
      if (tag.length() > 5) tag = tag.substring(0, 5);
      int tw = FrameBuffer::width3x5(tag);
      int tx = MATRIX_W - 1 - tw;
      if (tx > labelEnd + 2) {
        fb.text3x5(tx, y + 1, tag, preTagColor);
      }
    }
  }

  // Layout 2A. All three rows share the same right edges, including ties.
  void drawGolf(const GameInfo& g, uint32_t nowMs = 0, uint32_t slotElapsed = 0) {
    const uint32_t white = 0xEAF6FF, mint = 0x60FFA6, gold = 0xFFCE48;
    if (g.syncing) { message("PGA TOUR", "SYNCING", "", gold); return; }
    if (g.state == GS_PRE || !g.golf.scores.rows[0].name[0]) {
      centered(1, "PGA TOUR", mint);
      String name(g.golf.tournament);
      name.toUpperCase();
      while (name.length() && FrameBuffer::width3x5(name) > 62) name = name.substring(0, name.length()-1);
      fb.text3x5((64-FrameBuffer::width3x5(name))/2, 13, name, white);
      centered(23, g.state == GS_PRE ? g.statusText : "WAITING", gold);
      return;
    }
    fb.rect(2,1,1,6,white);
    fb.rect(3,1,3,1,0xFFDF5B);
    fb.rect(3,2,4,1,0xFFDF5B);
    fb.rect(3,3,2,1,0xFFB635);
    fb.text3x5(10,1,"PGA",mint);
    char round[3] = {'R', (char)('0' + constrain((int)g.period, 1, 9)), 0};
    const char* tag = g.state == GS_FINAL ? "F" : g.state == GS_BREAK ? "BR" : g.period > 4 ? "PO" : round;
    const bool golfFreshFinal = g.state == GS_FINAL && g.wentFinalMs != 0 &&
                                (int32_t)(nowMs - g.wentFinalMs) >= 0 &&
                                (nowMs - g.wentFinalMs) < FRESH_FINAL_KEEP_MS;
    const bool golfFinalFlash = golfFreshFinal &&
                                ((nowMs - g.wentFinalMs) < FINAL_FLASH_MS || slotElapsed < FINAL_FLASH_MS);
    const bool pulse = ((nowMs / 240) % 2) == 0;
    fb.text3x5(24,1,tag,golfFinalFlash ? (pulse ? 0x50FF90 : 0x144828) : mint);
    fb.text3x5(35,1,"TOT",gold);
    fb.text3x5(49,1,"THRU",0xB3D3F1);
    fb.hline(1,62,7,0x224257);
    int y = 10;
    for (const auto& row : g.golf.scores.rows) {
      if (!row.name[0]) break;
      char total[5], thru[4];
      Golf::total(total, row.score, g.golf.matchPlay);
      Golf::thru(thru, row.holes);
      int sx = 49 - FrameBuffer::width3x5(total);
      String name(row.name);
      while (name.length() && FrameBuffer::width3x5(name) > sx - 3) name = name.substring(0, name.length()-1);
      fb.text3x5(1,y,name,white);
      fb.text3x5(sx,y,total,g.golf.matchPlay || row.score < 0 ? gold : row.score == 0 ? white : 0x6DE7FF);
      fb.text3x5(62-FrameBuffer::width3x5(thru),y,thru,0xAAC7DD);
      y += 8;
    }
  }

  void drawGame(const GameInfo& g, uint32_t nowMs, uint32_t slotElapsed, uint32_t dwellMs = 0,
                bool showProgress = false) {
    fb.clear();
    if (g.league == L_PGA) { drawGolf(g, nowMs, slotElapsed); return; }
    bool showScore = g.state != GS_PRE && !g.syncing;
    bool awayWins = (g.state == GS_FINAL) && (g.awayScore > g.homeScore);
    bool homeWins = (g.state == GS_FINAL) && (g.homeScore > g.awayScore);
    bool awayLoses = (g.state == GS_FINAL) && (g.awayScore < g.homeScore);
    bool homeLoses = (g.state == GS_FINAL) && (g.homeScore < g.awayScore);

    uint32_t awayScoreCol = 0xFFFFFF, homeScoreCol = 0xFFFFFF;
    if (g.state == GS_FINAL) {
      if (awayLoses) awayScoreCol = 0x788292;
      if (homeLoses) homeScoreCol = 0x788292;
    } else if (showScore) {
      if (g.awayScore < g.homeScore) awayScoreCol = 0xB4BCC8;
      else if (g.homeScore < g.awayScore) homeScoreCol = 0xB4BCC8;
    }

    const bool freshFinal = g.state == GS_FINAL && g.wentFinalMs != 0 &&
                            (int32_t)(nowMs - g.wentFinalMs) >= 0 &&
                            (nowMs - g.wentFinalMs) < FRESH_FINAL_KEEP_MS;
    const bool finalFlash = freshFinal &&
                            ((nowMs - g.wentFinalMs) < FINAL_FLASH_MS || slotElapsed < FINAL_FLASH_MS);
    bool flash = g.lastScoreChangeMs && (nowMs - g.lastScoreChangeMs) < SCORE_FLASH_MS && g.state != GS_FINAL;
    bool pulse = ((nowMs / 240) % 2) == 0;
    const bool awayFlash = (flash && g.scoredSide == 1) || (finalFlash && awayWins);
    const bool homeFlash = (flash && g.scoredSide == 2) || (finalFlash && homeWins);
    if (awayFlash) awayScoreCol = pulse ? 0xFFD426 : 0xFFFFFF;
    if (homeFlash) homeScoreCol = pulse ? 0xFFD426 : 0xFFFFFF;

    bool hasBc = !strEmpty(g.broadcast);
    String preTop = showScore ? "" : String(leagueInfo(g.league).tag);
    String preBot = showScore ? "" : (hasBc ? String(g.broadcast) : String("VS"));
    uint32_t preBotCol = hasBc ? 0x7D92AE : 0x55647A;

    drawTeamRow(1, String(g.awayAbbr), g.awayColor, g.awaySecondary, g.awayRank, g.awayScore, showScore,
                g.possessionSide == 1 && g.state != GS_FINAL, awayWins, awayLoses, awayFlash, pulse,
                preTop, 0x9BB0CA, awayScoreCol);
    drawTeamRow(11, String(g.homeAbbr), g.homeColor, g.homeSecondary, g.homeRank, g.homeScore, showScore,
                g.possessionSide == 2 && g.state != GS_FINAL, homeWins, homeLoses, homeFlash, pulse,
                preBot, preBotCol, homeScoreCol);

    // Team-blended 1px stadium divider with subtle gold favorite jewel at center.
    uint32_t leftDiv = dim(awayLoses ? dim(g.awayColor, 0.60f) : g.awayColor, 0.32f);
    uint32_t rightDiv = dim(homeLoses ? dim(g.homeColor, 0.60f) : g.homeColor, 0.32f);
    for (int x = 0; x < MATRIX_W; x++) {
      float t = (float)x / (float)(MATRIX_W - 1);
      fb.set(x, 20, blend(leftDiv, rightDiv, t));
    }
    if (g.isFavorite) {
      fb.set(29, 20, 0x8F7118);
      fb.set(30, 20, 0xE6B822);
      fb.set(31, 20, 0xFFD84D);
      fb.set(32, 20, 0xFFD84D);
      fb.set(33, 20, 0xE6B822);
      fb.set(34, 20, 0x8F7118);
    }

    // Bottom broadcast scorebug row (y=23..29).
    if (g.state == GS_PRE) {
      String txt(g.statusText);
      if (txt.startsWith("TODAY ") && txt.length() > 6) {
        String timePart = txt.substring(6);
        int tagW = FrameBuffer::width3x5("TODAY");
        int timeW = FrameBuffer::width5x7Prop(timePart, 2);
        int gap = (tagW + 4 + timeW <= MATRIX_W - 2) ? 4 : 3;
        int totalW = tagW + gap + timeW;
        int x0 = max(0, (MATRIX_W - totalW) / 2);
        fb.text3x5(x0, 24, "TODAY", 0x8CA6C8);
        fb.text5x7Prop(x0 + tagW + gap, 23, timePart, 0x4CD4FF, 2);
      } else {
        int sp = 3;
        if (FrameBuffer::width5x7Prop(txt, 3) > MATRIX_W) sp = 2;
        while (txt.length() > 1 && FrameBuffer::width5x7Prop(txt, sp) > MATRIX_W)
          txt = txt.substring(0, txt.length() - 1);
        centered(23, txt, 0x4CD4FF, sp);
      }
    } else {
      // Right-anchored 3x5 league / broadcast / UPSET tag.
      String leagueTag = String(leagueInfo(g.league).tag);
      if (leagueTag.length() > 5) leagueTag = leagueTag.substring(0, 5);
      String broadcastTag(g.broadcast);
      if (broadcastTag.length() > 5) broadcastTag = broadcastTag.substring(0, 5);
      String meta = leagueTag;
      uint32_t metaCol = 0x9BAAC2;
      if (g.state == GS_LIVE && g.isUpsetAlert) {
        int phase = (int)((slotElapsed / 3000) % (broadcastTag.length() ? 3 : 2));
        if (phase == 1) {
          meta = "UPSET";
          metaCol = 0xFFD000;
        } else if (phase == 2 && broadcastTag.length()) {
          meta = broadcastTag;
        }
      } else if (broadcastTag.length() && ((slotElapsed / 3500) % 2 == 1)) {
        meta = broadcastTag;
      }

      String status(g.statusText);
      if (g.state == GS_LIVE) {
        // Left-aligned live clock/period (matches FINAL/HALF left edge); pick a layout that fits the WIDEST tag
        // so the clock never jitters horizontally when alternating between league (NFL) and broadcast (PRIME).
        auto pickLayout = [&](int tagW, int& sx, int& spaceW, int& rightEdge) -> bool {
          struct L { int sx, sp, re, gap; };
          static const L opts[3] = {
              {1, 3, MATRIX_W - 1, 2},
              {1, 2, MATRIX_W - 1, 1},
              {0, 2, MATRIX_W, 1},
          };
          for (const auto& o : opts) {
            int avail = (o.re - tagW) - o.sx - o.gap;
            if (FrameBuffer::width5x7Prop(status, o.sp) <= avail) {
              sx = o.sx; spaceW = o.sp; rightEdge = o.re;
              return true;
            }
          }
          return false;
        };

        int maxMetaW = FrameBuffer::width3x5(leagueTag);
        if (broadcastTag.length()) maxMetaW = max(maxMetaW, FrameBuffer::width3x5(broadcastTag));
        if (g.isUpsetAlert) maxMetaW = max(maxMetaW, FrameBuffer::width3x5("UPSET"));
        int sx = 1, spaceW = 3, rightEdge = MATRIX_W - 1;
        String drawMeta = meta;
        uint32_t drawMetaCol = metaCol;
        bool showMeta = pickLayout(maxMetaW, sx, spaceW, rightEdge);
        if (!showMeta) {
          showMeta = pickLayout(FrameBuffer::width3x5(meta), sx, spaceW, rightEdge);
          if (!showMeta && meta != leagueTag) {
            drawMeta = leagueTag;
            drawMetaCol = 0x9BAAC2;
            showMeta = pickLayout(FrameBuffer::width3x5(leagueTag), sx, spaceW, rightEdge);
          }
        }
        if (showMeta) {
          int metaX = rightEdge - FrameBuffer::width3x5(drawMeta);
          fb.text5x7Prop(sx, 23, status, 0xFFB833, spaceW);
          fb.text3x5(metaX, 24, drawMeta, drawMetaCol);
        } else {
          sx = 1; spaceW = 2;
          while (status.length() > 1 && FrameBuffer::width5x7Prop(status, spaceW) > MATRIX_W - sx - 1)
            status = status.substring(0, status.length() - 1);
          fb.text5x7Prop(sx, 23, status, 0xFFB833, spaceW);
        }
      } else {
        uint32_t col = (g.state == GS_FINAL)
                           ? (finalFlash ? (pulse ? 0x50FF90 : 0x144828) : 0x38EE7C)
                           : 0xFFE044;
        const int sx = 1, rightEdge = MATRIX_W - 1;
        int stW = FrameBuffer::width5x7Prop(status);
        String drawMeta = meta;
        bool showMeta = stW <= rightEdge - FrameBuffer::width3x5(drawMeta) - sx - 2;
        if (!showMeta && meta != leagueTag) {
          drawMeta = leagueTag;
          showMeta = stW <= rightEdge - FrameBuffer::width3x5(drawMeta) - sx - 2;
        }
        if (showMeta) {
          fb.text5x7Prop(sx, 23, status, col);
          fb.text3x5(rightEdge - FrameBuffer::width3x5(drawMeta), 24, drawMeta, 0x9BAAC2);
        } else {
          while (status.length() > 1 && FrameBuffer::width5x7Prop(status) > MATRIX_W - 2)
            status = status.substring(0, status.length() - 1);
          centered(23, status, col);
        }
      }
    }

    // Ultra-subtle 1px rotation progress hairline along bottom row y=31 when cycling games.
    if (showProgress && dwellMs > 0) {
      int fillW = (int)min((uint32_t)(MATRIX_W - 2), (uint32_t)((uint64_t)slotElapsed * (MATRIX_W - 2) / dwellMs));
      uint32_t trackCol = 0x10151F;
      uint32_t fillCol = g.isCrunchTime ? 0xA83818 : (g.isFavorite ? 0x5A4614 : 0x2B4366);
      for (int x = 1; x <= MATRIX_W - 2; x++) {
        fb.set(x, 31, (x - 1 < fillW) ? fillCol : trackCol);
      }
    }

    // Gentle 160ms ease-out entrance ramp on game switch.
    if (showProgress && slotElapsed < 160) {
      float u = slotElapsed / 160.0f;
      float ease = 1.0f - (1.0f - u) * (1.0f - u);
      fb.scaleAll(0.28f + 0.72f * ease);
    }
  }
};
