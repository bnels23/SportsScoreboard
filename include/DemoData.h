#pragma once
#include "Config.h"

// Self-contained mock games so every screen/behavior can be tested without real games.
class DemoData {
 public:
  uint8_t prevAway = 0, prevHome = 0;
  int pAway = -1, pHome = -1;

  void tick(std::vector<GameInfo>& games) {
    uint32_t ms = millis();
    uint32_t sec = ms / 1000;
    uint32_t ph = sec % 60;  // 60s cycle: 0-39 live, 40-54 halftime break, 55-59 live
    time_t now = time(nullptr);
    if (now < 100000) now = 1800000000;

    GameInfo g1;
    g1.key = "demo:1"; g1.league = L_CBB; g1.isFavorite = true;
    g1.awayAbbr = "ISU"; g1.homeAbbr = "IOWA"; g1.awayId = "66"; g1.homeId = "2294";
    g1.awayColor = 0xFF2233; g1.homeColor = 0xFFD000; g1.awayRank = 6;
    g1.broadcast = "ESPN";
    int awayS = 30 + (int)(ph < 55 ? ph / 3 : 18);
    int homeS = 28 + (int)(ph < 55 ? ph / 4 : 13);
    if (ph >= 40 && ph < 55) {
      g1.state = GS_BREAK; g1.isHalftime = true; g1.statusText = "HALF"; awayS = 30 + 13; homeS = 28 + 10;
    } else {
      g1.state = GS_LIVE;
      int remain = 1200 - (int)((ph < 40 ? ph : ph - 15) * 30);
      if (remain < 0) remain = 0;
      char b[16];
      snprintf(b, sizeof(b), "%d:%02d", remain / 60, remain % 60);
      g1.clockText = b;
      g1.statusText = String("1H ") + b;
    }
    g1.awayScore = awayS; g1.homeScore = homeS;
    if (pAway >= 0 && awayS != pAway) { g1.scoredSide = 1; lastChange = ms; scored = 1; }
    if (pHome >= 0 && homeS != pHome) { g1.scoredSide = 2; lastChange = ms; scored = 2; }
    pAway = awayS; pHome = homeS;
    g1.lastScoreChangeMs = lastChange;
    g1.scoredSide = scored;

    GameInfo g2;
    g2.key = "demo:2"; g2.league = L_WCBB; g2.isFavorite = true; g2.state = GS_FINAL;
    g2.awayAbbr = "UNI"; g2.homeAbbr = "IOWA"; g2.awayColor = 0xAA44FF; g2.homeColor = 0xFFD000;
    g2.awayScore = 99; g2.homeScore = 78; g2.statusText = "FINAL"; g2.broadcast = "BTN";

    GameInfo g3;
    g3.key = "demo:3"; g3.league = L_NFL; g3.state = GS_LIVE; g3.awayAbbr = "KC"; g3.homeAbbr = "BUF";
    g3.awayId = "12"; g3.homeId = "2"; g3.awayColor = 0xFF3344; g3.homeColor = 0x3377FF;
    g3.awayScore = 24; g3.homeScore = 21; g3.statusText = "Q3 8:42"; g3.clockText = "8:42";
    g3.possessionSide = (sec / 10) % 2 ? 1 : 2; g3.broadcast = "CBS";

    GameInfo g4;
    g4.key = "demo:4"; g4.league = L_WNBA; g4.isFavorite = true; g4.state = GS_PRE;
    g4.awayAbbr = "IND"; g4.homeAbbr = "NYL"; g4.awayColor = 0xFF2A3C; g4.homeColor = 0x44DDAA;
    g4.statusText = "SAT 7P"; g4.broadcast = "ESPN";

    GameInfo g5;
    g5.key = "demo:5"; g5.league = L_CFB; g5.isFavorite = true; g5.state = GS_PRE;
    g5.awayAbbr = "UNI"; g5.homeAbbr = "NDSU"; g5.awayColor = 0xAA44FF; g5.homeColor = 0xFFCC22;
    g5.statusText = "SAT 1P"; g5.broadcast = "ESPN+";

    GameInfo g6;
    g6.key = "demo:6"; g6.league = L_CFB; g6.state = GS_FINAL; g6.awayAbbr = "OSU"; g6.homeAbbr = "PSU";
    g6.awayRank = 4; g6.homeRank = 9; g6.awayColor = 0xFF3344; g6.homeColor = 0x4488FF;
    g6.awayScore = 31; g6.homeScore = 24; g6.statusText = "FINAL"; g6.broadcast = "FOX";

    games.clear();
    games.push_back(g1); games.push_back(g3); games.push_back(g2);
    games.push_back(g4); games.push_back(g5); games.push_back(g6);
    for (auto& g : games) g.startEpoch = now;
  }

 private:
  uint32_t lastChange = 0;
  uint8_t scored = 0;
};
