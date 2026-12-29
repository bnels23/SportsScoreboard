#pragma once
#include <algorithm>
#include <time.h>
#include "Config.h"

// The initial poll seeds the live feed. The next sweep adds team schedules
// and conferences. Only start a partial rotation if that sweep fails.
struct BoardStartup {
  enum Stage : uint8_t { Initial, Discovering, Fallback, Ready };
  Stage stage = Initial;

  bool canRotate() const { return stage == Ready || stage == Fallback; }

  bool canDisplay(const std::vector<GameInfo>& games, const char* pin) const {
    if (canRotate()) return true;
    if (strEmpty(pin)) return false;
    return std::any_of(games.begin(), games.end(), [&](const GameInfo& g) { return strEq(g.key, pin); });
  }

  void finishPoll(bool ok, bool paused, bool haveGames) {
    if (stage == Ready || paused) return;
    if (stage == Initial) {
      if (ok) stage = Discovering;
    } else if (ok) {
      stage = Ready;
    } else if (haveGames) {
      stage = Fallback;
    } else {
      stage = Initial;  // No usable feed. Retry from scratch with the no-data indicator.
    }
  }
};

// Live-first, date-aware game scheduler:
// 1. Solo big/featured live game (Favorite, Primetime/Playoff NFL, Marquee CFB/CBB/WBB/Playoffs):
//    - 100% locked on screen during play & timeouts, only leaving during explicit breaks (GS_BREAK)
//      or for a brief (~6s) late-game thriller peek (<=2m left, 1-possession game) when not in crunch itself.
// 2. Multiple big/featured live games:
//    - Favorite + Primetime/Playoff NFL (or 2+ Favorites): 50/50 split with score-change snap & timeout handoff.
//    - Favorite + other non-favorite marquee (e.g. Top-25 vs Top-25): Favorite dominates (~75-80%) with quick checks.
//    - Multiple non-favorite marquee games: alternate evenly with Crunch/Upset dwell boost (active over paused).
// 3. Regular live games only (no big live game):
//    - Live games lead ordered by excitement/priority (Crunch/Upset boosted, late blowouts demoted).
//    - Light live slate (1-3 live): also shows Tier 1 (Fav finals/today) & Tier 2 (today's finals/upcoming).
//    - Heavy live slate (4+ live): focuses tightly on live games + Tier 1 (Fav finals/today).
// 4. Idle (no live games) — one clean pass in 4 time tiers:
//    - Tier 1: Favorites — recent finals & playing today
//    - Tier 2: Other leagues — recent finals & playing today (in League Order)
//    - Tier 3: Favorites — upcoming later this week (soonest first)
//    - Tier 4: Other leagues — upcoming tomorrow / later this week (soonest first, when today slate isn't busy)
class RotationEngine {
 public:
  // Each game can occupy at most one slot in a cycle.
  static constexpr size_t MAX_SLOTS = HARD_MAX_BOARD_GAMES;

  template <typename T, size_t N>
  struct FixedList {
    T data[N];
    size_t n = 0;
    void clear() { n = 0; }
    bool empty() const { return n == 0; }
    size_t size() const { return n; }
    void push_back(const T& v) {
      if (n < N) data[n++] = v;
    }
    T& operator[](size_t i) { return data[i]; }
    const T& operator[](size_t i) const { return data[i]; }
    T* begin() { return data; }
    T* end() { return data + n; }
    const T* begin() const { return data; }
    const T* end() const { return data + n; }
  };

  struct Slot {
    int idx;
    uint32_t dwellMs;
  };

  char curKey[18] = "";
  int curPos = -1;
  uint32_t slotStart = 0;
  size_t peeksShown = 0;
  uint32_t lastSnapScoreMs = 0;
  bool showingBreak = false;

  // A sweep can reorder every index. Remember identities for one pass, and
  // consult this list only on a switch, not on each display frame.
  char seen[MAX_SLOTS][sizeof(GameInfo::key)];
  size_t seenCount = 0;

  bool seenThisPass(const char* key) const {
    for (size_t i = 0; i < seenCount; ++i)
      if (strEq(seen[i], key)) return true;
    return false;
  }

  void remember(const char* key, const std::vector<GameInfo>& games) {
    if (seenThisPass(key)) return;
    // If more than a board's worth of events arrive in one pass, reuse
    // the entry for a departed game, keeping every still-eligible key.
    if (seenCount == MAX_SLOTS) {
      for (auto& prior : seen) {
        if (std::none_of(games.begin(), games.end(), [&](const GameInfo& g) { return strEq(g.key, prior); })) {
          copyStr(prior, sizeof(prior), key);
          break;
        }
      }
      return;
    }
    copyStr(seen[seenCount++], sizeof(seen[0]), key);
  }

  void forget(const char* key) {
    for (size_t i = 0; i < seenCount; ++i) {
      if (!strEq(seen[i], key)) continue;
      --seenCount;
      if (i != seenCount) memcpy(seen[i], seen[seenCount], sizeof(seen[i]));
      return;
    }
  }

  // Reusable zero-heap scratch buffers (avoids ~300 malloc/free per second on Core 1).
  FixedList<int, MAX_SLOTS> featPlaying, featPaused, featBreak, otherLive, freshFeatFinal;
  FixedList<int, MAX_SLOTS> favTodayPre, favFuturePre, preIdxs, futureIdxs;
  FixedList<Slot, MAX_SLOTS> cycle;

  static bool isFeatured(const GameInfo& g) { return g.isFavorite || g.isPrimetime; }
  static bool isTier1Focus(const GameInfo& g) { return g.isFavorite || (g.league == L_NFL && g.isPrimetime); }

  static bool isSameLocalDay(time_t a, time_t b) {
    if (b <= MIN_VALID_EPOCH || a <= MIN_VALID_EPOCH) return true;
    struct tm ta, tb;
    localtime_r(&a, &ta);
    localtime_r(&b, &tb);
    return ta.tm_year == tb.tm_year && ta.tm_yday == tb.tm_yday;
  }

  // Extreme late-game thriller (<=2:00 left in final period or OT, within 1 possession) eligible for a brief peek.
  static bool isExtremeCrunch(const GameInfo& g) {
    if (g.state != GS_LIVE || g.inTimeout || g.league == L_MLB) return false;
    int reg = (g.league == L_CBB) ? 2 : (g.league == L_NHL ? 3 : 4);
    if (g.period < reg) return false;
    bool finalTwoMin = (g.period > reg) || (g.clockSec >= 0 && g.clockSec <= 120);
    if (!finalTwoMin) return false;
    int diff = abs(g.awayScore - g.homeScore);
    if (g.league == L_NFL || g.league == L_CFB) return diff <= 7;
    if (g.league == L_NHL) return diff <= 1;
    return diff <= 3;
  }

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
               const uint8_t* leagueOrder = nullptr, bool resetToStart = false,
               time_t wallNowOverride = 0) {
    // CASE 0: Manual Web Portal pin overrides everything until unpinned or game leaves the board.
    if (pinnedKey && pinnedKey[0]) {
      for (int i = 0; i < (int)games.size(); i++) {
        if (strEq(games[i].key, pinnedKey)) {
          if (hasMultiple) *hasMultiple = false;
          seenCount = 0;
          peeksShown = 0;
          showingBreak = games[i].state == GS_BREAK;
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

    if (resetToStart) {
      seenCount = 0;
      peeksShown = 0;
      curKey[0] = '\0';
    }
    uint8_t order[L_COUNT];
    for (int i = 0; i < L_COUNT; i++) order[i] = leagueOrder ? leagueOrder[i] : (uint8_t)i;
    normalizeLeagueOrder(order);
    uint8_t leagueRank[L_COUNT];
    for (int oi = 0; oi < L_COUNT; oi++) leagueRank[order[oi]] = (uint8_t)oi;

    featPlaying.clear();
    featPaused.clear();
    featBreak.clear();
    otherLive.clear();
    freshFeatFinal.clear();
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

    // Order regular live games by excitement/priority (Crunch & Upset first, blowouts demoted; League Order tiebreaker).
    std::sort(otherLive.begin(), otherLive.end(), [&](int a, int b) {
      if (games[a].priority != games[b].priority) return games[a].priority > games[b].priority;
      if (leagueRank[games[a].league] != leagueRank[games[b].league])
        return leagueRank[games[a].league] < leagueRank[games[b].league];
      return games[a].startEpoch < games[b].startEpoch;
    });

    size_t focusActiveCount = featPlaying.size() + featPaused.size();
    size_t focusTotalCount = focusActiveCount + featBreak.size();

    // Fresh featured final hold: keep a freshly finished favorite/marquee game on screen for 45s.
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

    cycle.clear();
    int breakCards = 0;
    bool allowScoreSnap = false;
    time_t wallNow = wallNowOverride ? wallNowOverride : time(nullptr);

    if (focusActiveCount > 0) {
      // Check if an active big game is itself in crunch time; if not, allow a brief peek at a 1-possession <=2m thriller.
      bool focusInCrunch = false;
      for (int i : featPlaying)
        if (games[i].isCrunchTime) focusInCrunch = true;
      int thrillerIdx = -1;
      if (!focusInCrunch) {
        for (int i : otherLive) {
          if (isExtremeCrunch(games[i])) {
            thrillerIdx = i;
            break;
          }
        }
      }

      uint32_t dualDwell = baseDwellMs * 3;
      if (dualDwell < 18000UL) dualDwell = 18000UL;
      if (dualDwell > 30000UL) dualDwell = 30000UL;
      uint32_t domDwell = baseDwellMs * 4;
      if (domDwell < 26000UL) domDwell = 26000UL;
      if (domDwell > 35000UL) domDwell = 35000UL;
      uint32_t checkDwell = baseDwellMs < 6000UL ? 6000UL : baseDwellMs;

      if (focusTotalCount == 1) {
        // CASE 1: Solo big game actively live (or brief timeout) -> 100% LOCKED (except brief <=2m thriller peek).
        int idx = !featPlaying.empty() ? featPlaying[0] : featPaused[0];
        if (thrillerIdx >= 0) {
          cycle.push_back({idx, domDwell});
          cycle.push_back({thrillerIdx, 6000UL});
        } else {
          cycle.push_back({idx, 60000UL});
        }
      } else {
        // CASE 2: Multiple big games live.
        allowScoreSnap = true;
        bool hasFavPlaying = false;
        size_t tier1Playing = 0;
        for (int i : featPlaying) {
          if (games[i].isFavorite) hasFavPlaying = true;
          if (isTier1Focus(games[i])) tier1Playing++;
        }

        if (!featPlaying.empty() && (!featPaused.empty() || !featBreak.empty())) {
          // Smart timeout/break handshake: actively playing big games dominate; paused/halftime get brief checks.
          for (int i : featPlaying) {
            uint32_t d;
            if (hasFavPlaying && !isTier1Focus(games[i])) {
              d = checkDwell;
            } else if (tier1Playing == 1 && hasFavPlaying) {
              d = domDwell;
            } else {
              d = featPlaying.size() == 1 ? domDwell : dualDwell;
              if (!hasFavPlaying && (games[i].isCrunchTime || games[i].isUpsetAlert)) {
                d = (d + 4000UL > 32000UL) ? 32000UL : (d + 4000UL);
              }
            }
            cycle.push_back({i, d});
          }
          for (int i : featPaused) cycle.push_back({i, checkDwell});
          for (int i : featBreak) cycle.push_back({i, checkDwell});
        } else if (!featPlaying.empty()) {
          // All big games actively playing:
          // - Favorite + Primetime/Playoff NFL (or 2+ Favorites): 50/50 split (dualDwell).
          // - Favorite + non-NFL marquee (e.g. Top-25 vs Top-25): Favorite dominates (domDwell vs checkDwell).
          // - 2+ non-favorite marquee games: alternate with Crunch/Upset dwell boost.
          bool hasNonTier1Playing = featPlaying.size() > tier1Playing;
          for (int i : featPlaying) {
            uint32_t d = dualDwell;
            if (hasFavPlaying) {
              if (!isTier1Focus(games[i])) d = checkDwell;
              else if (tier1Playing == 1 && hasNonTier1Playing) d = domDwell;
            } else if (games[i].isCrunchTime || games[i].isUpsetAlert) {
              d = (dualDwell + 4000UL > 32000UL) ? 32000UL : (dualDwell + 4000UL);
            }
            cycle.push_back({i, d});
          }
        } else {
          // All live big games currently in timeout -> alternate calmly among them.
          uint32_t toDwell = baseDwellMs * 2 < 14000UL ? 14000UL : baseDwellMs * 2;
          if (toDwell > 24000UL) toDwell = 24000UL;
          for (int i : featPaused) cycle.push_back({i, toDwell});
          for (int i : featBreak) cycle.push_back({i, baseDwellMs});
        }
        if (thrillerIdx >= 0) cycle.push_back({thrillerIdx, 6000UL});
      }
    } else if (!featBreak.empty()) {
      // CASE 3: Big game(s) at end-of-quarter / halftime / delay -> peek at up to 3 other live games (or finals/upcoming).
      uint32_t brkDwell = (baseDwellMs * 4UL) / 3UL;
      if (brkDwell > 15000UL) brkDwell = 15000UL;
      for (int i : featBreak) cycle.push_back({i, brkDwell});
      breakCards = (int)cycle.size();
      // Rotate through all eligible games in groups, including when the only
      // other cards available at halftime are finals or today's schedule.
      auto& peeks = otherLive;
      if (peeks.empty()) {
        for (int i = 0; i < (int)games.size(); ++i)
          if (!isFeatured(games[i]) && games[i].state == GS_FINAL) peeks.push_back(i);
      }
      if (peeks.empty()) {
        for (int i = 0; i < (int)games.size(); ++i)
          if (!isFeatured(games[i]) && games[i].state == GS_PRE && isSameLocalDay(games[i].startEpoch, wallNow))
            peeks.push_back(i);
      }
      for (int idx : peeks) {
        uint32_t d = baseDwellMs;
        if (games[idx].isCrunchTime || games[idx].isUpsetAlert) {
          d = baseDwellMs + 2500UL;
          if (d > 11000UL) d = 11000UL;
        }
        cycle.push_back({idx, d});
      }
      if (cycle.size() <= 2) {
        uint32_t d = smallCycleDwell(baseDwellMs, cycle.size());
        for (auto& sl : cycle)
          if (sl.dwellMs < d) sl.dwellMs = d;
      }
    } else if (!freshFeatFinal.empty()) {
      // CASE 3b: A big game just went FINAL (< 45s ago) -> hold it so you don't miss the final score!
      for (int i : freshFeatFinal) cycle.push_back({i, 45000UL});
    } else {
      // CASE 4: Regular live games only OR Idle (no live games).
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

      bool heavyLive = otherLive.size() >= 4;
      bool anyLive = !otherLive.empty();
      // Once any of today's games have started (live or already final today), clear previous-day finals.
      bool todayGamesStarted = anyLive;
      if (!todayGamesStarted) {
        for (const auto& g : games) {
          if (g.state == GS_FINAL && isSameLocalDay(g.startEpoch, wallNow)) {
            todayGamesStarted = true;
            break;
          }
        }
      }
      auto showFinal = [&](const GameInfo& g) -> bool {
        if (g.state != GS_FINAL) return false;
        if (!todayGamesStarted) return true;
        return isSameLocalDay(g.startEpoch, wallNow);
      };

      // Tier 1: Favorites — recent finals first (cleared once today's games start), then playing today.
      favTodayPre.clear();
      favFuturePre.clear();
      for (int i = 0; i < (int)games.size(); i++) {
        const auto& g = games[i];
        if (!g.isFavorite) continue;
        if (showFinal(g)) {
          cycle.push_back({i, finalDwellMs(g)});
        } else if (g.state == GS_PRE) {
          if (isSameLocalDay(g.startEpoch, wallNow)) favTodayPre.push_back(i);
          else favFuturePre.push_back(i);
        }
      }
      std::sort(favTodayPre.begin(), favTodayPre.end(),
                [&](int a, int b) { return games[a].startEpoch < games[b].startEpoch; });
      for (int i : favTodayPre) cycle.push_back({i, baseDwellMs});

      // Heavy live slate (4+ regular live games): stop after live games + Tier 1 Favorites.
      if (!heavyLive) {
        // Tier 2: Other leagues — recent finals (cleared once today's games start) & playing today, in League Order.
        for (int oi = 0; oi < L_COUNT; oi++) {
          int li = (int)order[oi];
          int maxFin = (li == L_NFL) ? 16 : (leagueInfo(li).college ? 12 : 8);
          int maxPre = (li == L_NFL) ? 16 : (leagueInfo(li).college ? 12 : 8);

          int finCount = 0;
          for (int i = 0; i < (int)games.size() && finCount < maxFin; i++) {
            if (!games[i].isFavorite && games[i].league == (LeagueId)li && showFinal(games[i])) {
              cycle.push_back({i, finalDwellMs(games[i])});
              finCount++;
            }
          }

          preIdxs.clear();
          for (int i = 0; i < (int)games.size(); i++) {
            const auto& g = games[i];
            if (g.isFavorite || g.league != (LeagueId)li || g.state != GS_PRE) continue;
            if (!isSameLocalDay(g.startEpoch, wallNow)) continue;
            preIdxs.push_back(i);
          }
          std::sort(preIdxs.begin(), preIdxs.end(), [&](int a, int b) {
            if (games[a].isPreferredConf != games[b].isPreferredConf) return games[a].isPreferredConf;
            if (games[a].startEpoch != games[b].startEpoch) return games[a].startEpoch < games[b].startEpoch;
            return games[a].priority > games[b].priority;
          });
          int preCount = 0;
          for (int i : preIdxs) {
            if (preCount >= maxPre) break;
            cycle.push_back({i, preDwell});
            preCount++;
          }
        }

        // Idle only (0 live games): Tier 3 (future Favorites) + Tier 4 (future other leagues when slate isn't busy).
        if (!anyLive) {
          std::sort(favFuturePre.begin(), favFuturePre.end(),
                    [&](int a, int b) { return games[a].startEpoch < games[b].startEpoch; });
          for (int i : favFuturePre) cycle.push_back({i, baseDwellMs});

          // Show future non-favorite games when today/finals/favorites aren't already a busy slate (<16 cards).
          if (cycle.size() < 16) {
            futureIdxs.clear();
            for (int i = 0; i < (int)games.size(); i++) {
              const auto& g = games[i];
              if (g.isFavorite || g.state != GS_PRE) continue;
              if (isSameLocalDay(g.startEpoch, wallNow)) continue;
              futureIdxs.push_back(i);
            }
            // Soonest-first across leagues, breaking ties by user League Order, then priority.
            std::sort(futureIdxs.begin(), futureIdxs.end(), [&](int a, int b) {
              if (games[a].startEpoch != games[b].startEpoch) return games[a].startEpoch < games[b].startEpoch;
              if (leagueRank[games[a].league] != leagueRank[games[b].league])
                return leagueRank[games[a].league] < leagueRank[games[b].league];
              return games[a].priority > games[b].priority;
            });
            size_t maxFutureTotal = 24;
            for (int i : futureIdxs) {
              if (cycle.size() >= maxFutureTotal) break;
              cycle.push_back({i, preDwell});
            }
          }
        }
      }

      if (cycle.size() <= 4) {
        uint32_t d = smallCycleDwell(baseDwellMs, cycle.size());
        for (auto& sl : cycle)
          if (sl.dwellMs < d) sl.dwellMs = d;
      }
    }

    if (!breakCards) peeksShown = 0;
    if (hasMultiple) *hasMultiple = cycle.size() > 1;
    if (cycle.empty()) {
      if (slotDwellOut) *slotDwellOut = baseDwellMs;
      return false;
    }

    int pos = -1;
    if (!resetToStart) {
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
    }

    // A long live lock must not consume the first break card's dwell.
    if (pos >= 0 && !showingBreak && games[cycle[pos].idx].state == GS_BREAK) slotStart = now;

    int snapPos = -1;
    if (pos >= 0 && !forceNext && allowScoreSnap && (now - slotStart) >= 6000UL) {
      for (int k = 0; k < (int)cycle.size(); ++k) {
        if (k == pos) continue;
        const auto& g = games[cycle[k].idx];
        if (g.lastScoreChangeMs && g.lastScoreChangeMs != lastSnapScoreMs && (now - g.lastScoreChangeMs) < 3500UL &&
            isFeatured(g) && (cycle.size() == 2 || !seenThisPass(g.key))) {
          snapPos = k;
          lastSnapScoreMs = g.lastScoreChangeMs;
          break;
        }
      }
    }

    const int count = (int)cycle.size();
    if (pos < 0 || snapPos >= 0 || forceNext || now - slotStart >= cycle[pos].dwellMs) {
      if (curKey[0]) remember(curKey, games);
      int next = snapPos;
      // Continue after the current game, skipping cards already displayed even
      // if a poll moved them. If it vanished, take the first unseen card.
      for (int step = 1; next < 0 && step <= count; ++step) {
        int k = (pos + step) % count;
        if (!seenThisPass(games[cycle[k].idx].key)) next = k;
      }
      if (next < 0) {
        seenCount = 0;
        next = pos == 0 && count > 1 ? 1 : 0;
      } else if (breakCards && next >= breakCards && peeksShown >= 3) {
        // Return to the featured games after three checks. Keep the rest of
        // the pass intact even if a sweep reordered the games during halftime.
        for (int i : featBreak) forget(games[i].key);
        next = 0;
      }
      peeksShown = breakCards && next >= breakCards ? peeksShown + 1 : 0;
      pos = next;
      slotStart = now;
    }

    out = games[cycle[pos].idx];
    showingBreak = out.state == GS_BREAK;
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
