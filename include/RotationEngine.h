#pragma once
#include "Config.h"

// Picks which game to show: live favorites are pinned; during their breaks we cycle other live games.
class RotationEngine {
 public:
  String curKey;
  uint32_t slotStart = 0;

  // Returns false when there is nothing to show.
  bool current(const std::vector<GameInfo>& games, uint32_t now, uint32_t dwellMs, GameInfo& out,
               uint32_t& slotElapsed, bool* hasMultiple = nullptr, bool forceNext = false) {
    std::vector<int> list;
    for (int i = 0; i < (int)games.size(); i++)
      if (games[i].isFavorite && games[i].state == GS_LIVE) list.push_back(i);
    if (list.empty()) {
      std::vector<int> brk;
      for (int i = 0; i < (int)games.size(); i++)
        if (games[i].isFavorite && games[i].state == GS_BREAK) brk.push_back(i);
      if (!brk.empty()) {
        bool halftime = false;
        for (int i : brk) {
          list.push_back(i);
          if (games[i].isHalftime) halftime = true;
        }
        int others = 0;
        for (int i = 0; i < (int)games.size(); i++)
          if (!games[i].isFavorite && (games[i].state == GS_LIVE || games[i].state == GS_BREAK)) {
            list.push_back(i);
            others++;
          }
        if (halftime && others == 0) {  // nothing else live: show a few top finals/upcoming
          int added = 0;
          for (int i = 0; i < (int)games.size() && added < 3; i++)
            if (!games[i].isFavorite && games[i].state == GS_FINAL) {
              list.push_back(i);
              added++;
            }
        }
      } else {
        for (int i = 0; i < (int)games.size(); i++) list.push_back(i);  // already priority sorted
      }
    }
    if (hasMultiple) *hasMultiple = list.size() > 1;
    if (list.empty()) return false;
    int pos = -1;
    for (int k = 0; k < (int)list.size(); k++)
      if (games[list[k]].key == curKey) pos = k;
    if (pos < 0) {
      pos = 0;
      slotStart = now;
    } else if ((forceNext || now - slotStart >= dwellMs) && list.size() > 1) {
      pos = (pos + 1) % list.size();
      slotStart = now;
    } else if (now - slotStart >= dwellMs) {
      slotStart = now;
    }
    out = games[list[pos]];
    curKey = out.key;
    slotElapsed = now - slotStart;
    return true;
  }

  static bool hasLiveImportant(const std::vector<GameInfo>& games) {
    for (auto& g : games) {
      if (g.state != GS_LIVE && g.state != GS_BREAK) continue;
      if (g.isFavorite || g.awayRank || g.homeRank || g.league == L_NFL || g.league == L_WNBA) return true;
    }
    return false;
  }

  static bool hasLiveFavorite(const std::vector<GameInfo>& games) {
    for (auto& g : games)
      if (g.isFavorite && (g.state == GS_LIVE || g.state == GS_BREAK)) return true;
    return false;
  }
};
