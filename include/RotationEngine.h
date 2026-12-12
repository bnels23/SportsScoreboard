#pragma once
#include <algorithm>
#include <time.h>
#include "Config.h"

// Live-first game scheduler:
// 1. Solo focus game (favorite, primetime NFL, or sole live game of the night):
//    - 100% locked on screen during play & timeouts, refreshing every 3s.
//    - Only leaves during explicit end-of-quarter / halftime / delay (GS_BREAK) or game over (GS_FINAL).
// 2. Multiple focus games live (e.g., Favorite + Primetime NFL):
//    - Both actively playing: alternates smoothly 50/50 (~18-21s each) with live score-change snap.
//    - One actively playing while another is in timeout/commercial or break: prioritizes the active game
//      (~80%+ screen time) with quick score checks on the paused focus game until it resumes.
// 3. Focus game(s) at end-of-quarter / halftime / delay (GS_BREAK):
//    - Cycles through other live games (or top recent finals / upcoming if no other live games exist),
//      snapping immediately back as soon as play resumes.
// 4. Multiple non-featured live games (no favorite / primetime NFL live):
//    - Cycles all live games calmly (no pregame/final clutter).
// 5. Idle (no games live):
//    - Structured cycle: Favorite Teams (recent finals -> upcoming) followed by each sport in turn
//      (recent finals from tonight/yesterday -> upcoming games for today/tomorrow).
class RotationEngine {
 public:
  char curKey[18] = "";
  int curPos = -1;
  uint32_t slotStart = 0;
  size_t peekIdx = 0;
  uint32_t lastSnapScoreMs = 0;

  static bool isFeatured(const GameInfo& g) { return g.isFavorite || g.isPrimetime; }

  static uint32_t smallCycleDwell(uint32_t baseDwellMs, size_t count) {
    uint32_t mult = 1;
    if (count <= 2) mult = 3;
    else if (count <= 4) mult = 2;
    uint32_t d = baseDwellMs * mult;
    uint32_t cap = baseDwellMs > 30000UL ? baseDwellMs : 30000UL;
    return d > cap ? cap : d;
  }

  bool current(const std::vector<GameInfo>& games, uint32_t now, uint32_t baseDwellMs, GameInfo& out,
               uint32_t& slotElapsed, bool* hasMultiple = nullptr, bool forceNext = false,
               uint32_t* slotDwellOut = nullptr, const char* pinnedKey = nullptr,
               const uint8_t* leagueOrder = nullptr) {
    struct Slot {
      int idx;
      uint32_t dwellMs;
    };

    // CASE 0: Manual Web Portal pin overrides everything until unpinned or game leaves the board.
    if (pinnedKey && pinnedKey[0]) {
      for (int i = 0; i < (int)games.size(); i++) {
        if (strEq(games[i].key, pinnedKey)) {
          if (hasMultiple) *hasMultiple = false;
          if (!strEq(curKey, games[i].key)) {
            copyStr(curKey, sizeof(curKey), games[i].key);
            slotStart = now;
          } else if ((now - slotStart) >= 60000UL) {
            slotStart = now;
          }
          out = games[i];
          slotElapsed = now - slotStart;
          if (slotDwellOut) *slotDwellOut = 60000UL;
          return true;
        }
      }
    }

    std::vector<int> featPlaying, featPaused, featBreak, otherLive;
    for (int i = 0; i < (int)games.size(); i++) {
      const auto& g = games[i];
      if (g.state != GS_LIVE && g.state != GS_BREAK) continue;
      if (isFeatured(g)) {
        if (g.state == GS_BREAK) featBreak.push_back(i);
        else if (g.inTimeout) featPaused.push_back(i);
        else featPlaying.push_back(i);
      } else {
        otherLive.push_back(i);
      }
    }

    size_t focusActiveCount = featPlaying.size() + featPaused.size();
    size_t focusTotalCount = focusActiveCount + featBreak.size();

    // Fresh featured final hold: keep a freshly finished favorite/marquee game on screen for 45s.
    std::vector<int> freshFeatFinal;
    for (int i = 0; i < (int)games.size(); i++) {
      const auto& g = games[i];
      if (isFeatured(g) && g.state == GS_FINAL && g.wentFinalMs != 0 && (now - g.wentFinalMs < 45000UL)) {
        freshFeatFinal.push_back(i);
      }
    }

    auto finalDwellMs = [&](const GameInfo& g) -> uint32_t {
      if (g.state == GS_FINAL && g.wentFinalMs != 0) {
        uint32_t age = now - g.wentFinalMs;
        if (age < 60000UL) return baseDwellMs > 45000UL ? baseDwellMs : 45000UL;
        if (age < 300000UL) return baseDwellMs > 30000UL ? baseDwellMs : 30000UL;
      }
      return baseDwellMs;
    };

    std::vector<Slot> cycle;
    size_t peekAdvance = 0;
    bool allowScoreSnap = false;

    if (focusActiveCount > 0) {
      if (focusTotalCount == 1) {
        // CASE 1: Solo focus game actively live (or brief timeout) -> 100% LOCKED on screen!
        int idx = !featPlaying.empty() ? featPlaying[0] : featPaused[0];
        cycle.push_back({idx, 60000UL});
      } else {
        // CASE 2: Multiple focus games live (e.g., Favorite + Primetime NFL).
        allowScoreSnap = true;
        uint32_t dualDwell = baseDwellMs * 3;
        if (dualDwell < 18000UL) dualDwell = 18000UL;
        if (dualDwell > 30000UL) dualDwell = 30000UL;

        if (!featPlaying.empty() && (!featPaused.empty() || !featBreak.empty())) {
          // Smart timeout/break handshake: prioritize actively playing focus game(s) (~80%+ time),
          // with brief checks on paused/halftime focus game(s) so you never lose track of their score.
          uint32_t prioDwell = featPlaying.size() == 1 ? (baseDwellMs * 4 < 28000UL ? 28000UL : baseDwellMs * 4) : dualDwell;
          if (prioDwell > 35000UL) prioDwell = 35000UL;
          uint32_t checkDwell = baseDwellMs < 6000UL ? 6000UL : baseDwellMs;
          for (int i : featPlaying) cycle.push_back({i, prioDwell});
          for (int i : featPaused) cycle.push_back({i, checkDwell});
          for (int i : featBreak) cycle.push_back({i, checkDwell});
        } else if (!featPlaying.empty()) {
          // All focus games actively playing -> smooth 50/50 alternation!
          for (int i : featPlaying) cycle.push_back({i, dualDwell});
        } else {
          // All live focus games currently in timeout -> alternate calmly among focus games.
          uint32_t toDwell = baseDwellMs * 2 < 14000UL ? 14000UL : baseDwellMs * 2;
          if (toDwell > 24000UL) toDwell = 24000UL;
          for (int i : featPaused) cycle.push_back({i, toDwell});
          for (int i : featBreak) cycle.push_back({i, baseDwellMs});
        }
      }
    } else if (!featBreak.empty()) {
      // CASE 3: Focus game(s) at end-of-quarter / halftime / delay -> cycle other live games!
      for (int i : featBreak) cycle.push_back({i, baseDwellMs});
      if (!otherLive.empty()) {
        size_t nPeek = otherLive.size() < 3 ? otherLive.size() : 3;
        size_t start = peekIdx % otherLive.size();
        for (size_t k = 0; k < nPeek; k++) {
          cycle.push_back({otherLive[(start + k) % otherLive.size()], baseDwellMs});
        }
        peekAdvance = nPeek;
      } else {
        // No other games live during break: show top recent finals (or upcoming if none).
        int added = 0;
        for (int i = 0; i < (int)games.size() && added < 3; i++) {
          if (!isFeatured(games[i]) && games[i].state == GS_FINAL) {
            cycle.push_back({i, baseDwellMs});
            added++;
          }
        }
        if (added == 0) {
          for (int i = 0; i < (int)games.size() && added < 3; i++) {
            if (!isFeatured(games[i]) && games[i].state == GS_PRE) {
              cycle.push_back({i, baseDwellMs});
              added++;
            }
          }
        }
      }
      uint32_t d = smallCycleDwell(baseDwellMs, cycle.size());
      for (auto& sl : cycle) sl.dwellMs = d;
    } else if (!freshFeatFinal.empty()) {
      // CASE 3b: A featured game just went FINAL (< 45s ago) -> hold it so you don't miss the final score!
      for (int i : freshFeatFinal) cycle.push_back({i, 45000UL});
    } else {
      // CASE 4: No featured game live -> cycle any non-featured live games, recent finals, and upcoming games.
      // Adaptive dwell: live gets full dwell (extended for crunch/upset), upcoming gets snappy glance dwell.
      uint32_t preDwell = (baseDwellMs * 2UL) / 3UL;
      if (preDwell < 4000UL) preDwell = 4000UL;
      if (preDwell > baseDwellMs) preDwell = baseDwellMs;

      for (int i : otherLive) {
        uint32_t d = baseDwellMs;
        if (games[i].isCrunchTime || games[i].isUpsetAlert) {
          d = baseDwellMs + 3000UL;
          if (d > 12000UL) d = 12000UL;
        }
        cycle.push_back({i, d});
      }

      time_t wallNow = time(nullptr);
      bool busyLiveDay = otherLive.size() >= 2;
      // On busy live game days, keep upcoming focused on imminent games (<=8h); otherwise next 36h (full week for NFL).
      time_t soonCutoff = (wallNow > MIN_VALID_EPOCH) ? (wallNow + (busyLiveDay ? 8L * 3600L : 36L * 3600L)) : 0;

      // Block 1: Favorite teams — recent finals first, then chronological upcoming games.
      std::vector<int> favAnchor;
      for (int i = 0; i < (int)games.size(); i++) {
        if (games[i].isFavorite && games[i].state == GS_FINAL) {
          cycle.push_back({i, finalDwellMs(games[i])});
          favAnchor.push_back(i);
        }
      }
      std::vector<int> favPre;
      for (int i = 0; i < (int)games.size(); i++) {
        if (games[i].isFavorite && games[i].state == GS_PRE) favPre.push_back(i);
      }
      std::sort(favPre.begin(), favPre.end(), [&](int a, int b) { return games[a].startEpoch < games[b].startEpoch; });
      for (int i : favPre) {
        cycle.push_back({i, baseDwellMs});
        favAnchor.push_back(i);
      }

      // Block 2: Each sport in order — full NFL slate (up to 16), generous Power 4/5 college (up to 12), others (8).
      std::vector<Slot> body;
      uint8_t order[L_COUNT];
      for (int i = 0; i < L_COUNT; i++) order[i] = leagueOrder ? leagueOrder[i] : (uint8_t)i;
      normalizeLeagueOrder(order);
      for (int oi = 0; oi < L_COUNT; oi++) {
        int li = (int)order[oi];
        int maxFin = (li == L_NFL) ? 16 : (leagueInfo(li).college ? 12 : 8);
        int maxPre = (li == L_NFL) ? 16 : (leagueInfo(li).college ? 12 : 8);

        int finCount = 0;
        for (int i = 0; i < (int)games.size() && finCount < maxFin; i++) {
          if (!games[i].isFavorite && games[i].league == (LeagueId)li && games[i].state == GS_FINAL) {
            body.push_back({i, finalDwellMs(games[i])});
            finCount++;
          }
        }

        std::vector<int> preIdxs;
        for (int i = 0; i < (int)games.size(); i++) {
          const auto& g = games[i];
          if (g.isFavorite || g.league != (LeagueId)li || g.state != GS_PRE) continue;
          // Show full current week for NFL (unless busy live day); otherwise apply soonCutoff.
          if (li != L_NFL && soonCutoff && g.startEpoch > soonCutoff) continue;
          if (li == L_NFL && busyLiveDay && soonCutoff && g.startEpoch > soonCutoff) continue;
          preIdxs.push_back(i);
        }
        // If a weekly sport (e.g. CFB mid-week) has no finals or games in soonCutoff, include upcoming week.
        if (finCount == 0 && preIdxs.empty() && !busyLiveDay) {
          for (int i = 0; i < (int)games.size(); i++) {
            const auto& g = games[i];
            if (!g.isFavorite && g.league == (LeagueId)li && g.state == GS_PRE) preIdxs.push_back(i);
          }
        }
        // Sort upcoming chronologically, with user-preferred conferences leading each college block.
        std::sort(preIdxs.begin(), preIdxs.end(), [&](int a, int b) {
          if (games[a].isPreferredConf != games[b].isPreferredConf) return games[a].isPreferredConf;
          if (games[a].startEpoch != games[b].startEpoch) return games[a].startEpoch < games[b].startEpoch;
          return games[a].priority > games[b].priority;
        });
        int preCount = 0;
        for (int i : preIdxs) {
          if (preCount >= maxPre) break;
          body.push_back({i, preDwell});
          preCount++;
        }
      }

      // Favorite heartbeat interleave: on big slates (>12 cards), re-surface a favorite every 12 slots.
      size_t favCursor = 0;
      for (size_t k = 0; k < body.size(); k++) {
        if (k > 0 && (k % 12 == 0) && !favAnchor.empty() && (cycle.size() + body.size() > 14)) {
          int fIdx = favAnchor[favCursor % favAnchor.size()];
          favCursor++;
          cycle.push_back({fIdx, baseDwellMs});
        }
        cycle.push_back(body[k]);
      }

      if (cycle.size() <= 4) {
        uint32_t d = smallCycleDwell(baseDwellMs, cycle.size());
        for (auto& sl : cycle)
          if (sl.dwellMs < d) sl.dwellMs = d;
      }
    }

    if (hasMultiple) *hasMultiple = cycle.size() > 1;
    if (cycle.empty()) {
      if (slotDwellOut) *slotDwellOut = baseDwellMs;
      return false;
    }

    int pos = -1;
    if (curPos >= 0 && curPos < (int)cycle.size() && strEq(games[cycle[curPos].idx].key, curKey)) {
      pos = curPos;
    } else {
      for (int k = 0; k < (int)cycle.size(); k++) {
        if (strEq(games[cycle[k].idx].key, curKey)) {
          pos = k;
          break;
        }
      }
    }

    if (pos < 0) {
      pos = 0;
      slotStart = now;
    } else {
      // Score-change snap when alternating between multiple focus live games:
      // if an off-screen focus game just scored, jump straight to it (with 6s anti-ping-pong guard).
      int snapPos = -1;
      if (allowScoreSnap && cycle.size() > 1 && (now - slotStart) >= 6000UL) {
        for (int k = 0; k < (int)cycle.size(); k++) {
          if (k == pos) continue;
          const auto& g = games[cycle[k].idx];
          if (g.lastScoreChangeMs && g.lastScoreChangeMs != lastSnapScoreMs && (now - g.lastScoreChangeMs) < 3500UL) {
            snapPos = k;
            lastSnapScoreMs = g.lastScoreChangeMs;
            break;
          }
        }
      }

      if (snapPos >= 0) {
        pos = snapPos;
        slotStart = now;
      } else {
        uint32_t curDwell = cycle[pos].dwellMs;
        bool expired = (now - slotStart) >= curDwell;
        if ((forceNext || expired) && cycle.size() > 1) {
          int nextPos = (pos + 1) % (int)cycle.size();
          if (nextPos == 0 && peekAdvance > 0 && !otherLive.empty()) {
            peekIdx = (peekIdx + peekAdvance) % otherLive.size();
          }
          pos = nextPos;
          slotStart = now;
        } else if (expired) {
          slotStart = now;
        }
      }
    }

    out = games[cycle[pos].idx];
    copyStr(curKey, sizeof(curKey), out.key);
    curPos = pos;
    slotElapsed = now - slotStart;
    if (slotDwellOut) *slotDwellOut = cycle[pos].dwellMs;
    return true;
  }

  static bool hasLiveImportant(const std::vector<GameInfo>& games) {
    for (auto& g : games) {
      if (g.state != GS_LIVE && g.state != GS_BREAK) continue;
      if (g.isFavorite || g.isPrimetime || g.awayRank || g.homeRank || g.league == L_NFL || g.league == L_WNBA)
        return true;
    }
    return false;
  }

  static bool hasLiveFavorite(const std::vector<GameInfo>& games) {
    for (auto& g : games)
      if (g.isFavorite && (g.state == GS_LIVE || g.state == GS_BREAK)) return true;
    return false;
  }
};
