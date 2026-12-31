#pragma once
#include <algorithm>
#include <time.h>
#include "Config.h"
#include "GameSelection.h"
#include "ReleaseRules.h"

// Confirmed top-priority games can join during the initial poll. Once favorite
// leagues have been checked with no live favorites, other live games can start
// immediately so boot stays fast even when favorites are off.
struct BoardStartup {
  enum Stage : uint8_t { Initial, Discovering, Fallback, Ready };
  Stage stage = Initial;
  bool startedLive = false;
  bool favoritesChecked = false;
  bool fastIdleReady = false;

  bool canRotate() const { return stage == Ready || stage == Fallback; }
  bool canShowIdle() const { return canRotate() || fastIdleReady; }

  bool canStartLive(const GameInfo& g, const GamePriority& rules = GamePriority()) const {
    const bool startupMarquee = g.league == L_CFB && rules.marquee(g) && !startedLive;
    const bool eligible = rules.top(g) || startupMarquee || (favoritesChecked && g.league != L_PGA);
    const bool liveState = g.state == GS_LIVE || (favoritesChecked && g.state == GS_BREAK && g.league != L_PGA);
    return !canRotate() && eligible && g.observedMs && liveState && !strEmpty(g.eventId);
  }

  bool canDisplay(const std::vector<GameInfo>& games, const char* pin) const {
    if (canShowIdle() || startedLive) return true;
    if (strEmpty(pin)) return false;
    return std::any_of(games.begin(), games.end(), [&](const GameInfo& g) { return strEq(g.key, pin); });
  }

  void finishPoll(bool ok, bool paused, bool haveGames, bool complete = false, bool idleReady = false) {
    if (stage == Ready || paused) return;
    if (stage == Initial) {
      if (ok) {
        stage = complete ? Ready : Discovering;
        if (complete || idleReady) fastIdleReady = true;
      }
    } else if (ok) {
      stage = Ready;
      fastIdleReady = true;
    } else if (haveGames || fastIdleReady) {
      stage = Fallback;
      fastIdleReady = true;
    } else {
      stage = Initial;  // No usable feed. Retry from scratch with the no-data indicator.
    }
  }
};

// Team intermissions sit out while another game is playing. With a favorite
// at intermission, show the remaining active favorites or the full live slate.
// 1. Playing favorites share only with explicitly opted-in NFL night games.
// 2. Enabled marquee games can take focus when that group is empty.
// 3. Regular live games rotate in priority order at the configured interval.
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
  uint32_t curDwellMs = 0;
  size_t peeksShown = 0;
  uint32_t lastSnapScoreMs = 0;
  bool showingBreak = false;
  bool showingLive = false;
  bool showingMixed = false;
  bool showingFinal = false;
  bool coveringIntermission = false;

  // A sweep can reorder every index. Remember identities for one pass, and
  // consult this list only on a switch, not on each display frame.
  char seen[MAX_SLOTS][sizeof(GameInfo::key)];
  size_t seenCount = 0;
  static constexpr size_t MAX_SHOWN_FINALS = 24;
  char shownFinals[MAX_SHOWN_FINALS][sizeof(GameInfo::key)] = {};
  size_t shownFinalCount = 0;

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

  bool finalAlreadyShown(const char* key) const {
    for (size_t i = 0; i < shownFinalCount; ++i)
      if (strEq(shownFinals[i], key)) return true;
    return false;
  }

  void markFinalShown(const char* key, const std::vector<GameInfo>& games) {
    if (!key || !key[0] || finalAlreadyShown(key)) return;
    if (shownFinalCount == MAX_SHOWN_FINALS) {
      for (auto& prior : shownFinals) {
        if (std::none_of(games.begin(), games.end(), [&](const GameInfo& g) { return strEq(g.key, prior); })) {
          copyStr(prior, sizeof(prior), key);
          return;
        }
      }
      memmove(shownFinals[0], shownFinals[1], (MAX_SHOWN_FINALS - 1) * sizeof(shownFinals[0]));
      copyStr(shownFinals[MAX_SHOWN_FINALS - 1], sizeof(shownFinals[0]), key);
      return;
    }
    copyStr(shownFinals[shownFinalCount++], sizeof(shownFinals[0]), key);
  }

  void forgetFinalShown(const char* key) {
    for (size_t i = 0; i < shownFinalCount; ++i) {
      if (!strEq(shownFinals[i], key)) continue;
      --shownFinalCount;
      if (i != shownFinalCount) memcpy(shownFinals[i], shownFinals[shownFinalCount], sizeof(shownFinals[i]));
      return;
    }
  }

  // Reusable zero-heap scratch buffers (avoids ~300 malloc/free per second on Core 1).
  FixedList<int, MAX_SLOTS> featPlaying, featPaused, featBreak, otherLive;
  FixedList<int, MAX_SLOTS> freshTopFinal, freshFeatFinal, freshOtherFinal;
  FixedList<int, MAX_SLOTS> favTodayPre, favFuturePre, preIdxs, futureIdxs;
  FixedList<Slot, MAX_SLOTS> cycle;

  static bool isIntermission(const GameInfo& g) {
    // Golf reports a round break or suspension through tournament status.
    return g.state == GS_BREAK && !strEq(g.statusText, "DELAY");
  }
  static bool stopped(const GameInfo& g) {
    return ENABLE_TIMEOUT_ROTATION && g.state == GS_LIVE && supportsTimeoutRotation(g.league) && g.confirmedTimeout;
  }
  static bool isMajor(const GameInfo& g) {
    return g.league == L_PGA && g.golf.tier == GolfTier::Major;
  }

  static bool isSameLocalDay(time_t a, time_t b) {
    if (b <= MIN_VALID_EPOCH || a <= MIN_VALID_EPOCH) return true;
    struct tm ta, tb;
    localtime_r(&a, &ta);
    localtime_r(&b, &tb);
    return ta.tm_year == tb.tm_year && ta.tm_yday == tb.tm_yday;
  }

  // Extreme late-game thriller (<=2:00 left in final period or OT, within 1 possession) eligible for a brief peek.
  static bool isExtremeCrunch(const GameInfo& g) {
    if (g.state != GS_LIVE || g.inTimeout || g.league == L_MLB || g.league == L_PGA) return false;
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
               time_t wallNowOverride = 0, bool discovering = false,
               const GamePriority& rules = GamePriority()) {
    // CASE 0: Manual Web Portal pin overrides everything until unpinned or game leaves the board.
    if (pinnedKey && pinnedKey[0]) {
      for (int i = 0; i < (int)games.size(); i++) {
        if (strEq(games[i].key, pinnedKey)) {
          if (hasMultiple) *hasMultiple = false;
          seenCount = 0;
          peeksShown = 0;
          showingBreak = games[i].state == GS_BREAK;
          showingLive = showingBreak || games[i].state == GS_LIVE;
          showingFinal = false;
          curDwellMs = 60000UL;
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

    for (const auto& g : games) {
      if (g.state == GS_LIVE || g.state == GS_BREAK) forgetFinalShown(g.key);
    }
    if (showingFinal && curKey[0]) {
      const bool anyLiveNow = std::any_of(games.begin(), games.end(), [](const GameInfo& g) {
        return g.state == GS_LIVE || g.state == GS_BREAK;
      });
      uint32_t limit = curDwellMs;
      const uint32_t liveFinalCap = baseDwellMs > FRESH_FINAL_HOLD_MS ? baseDwellMs : FRESH_FINAL_HOLD_MS;
      if (anyLiveNow && limit > liveFinalCap) limit = liveFinalCap;
      if (resetToStart || forceNext || (limit > 0 && now - slotStart >= limit)) {
        markFinalShown(curKey, games);
        remember(curKey, games);
        showingFinal = false;
      }
    }

    uint8_t order[L_COUNT];
    for (int i = 0; i < L_COUNT; i++) order[i] = leagueOrder ? leagueOrder[i] : (uint8_t)i;
    normalizeLeagueOrder(order);
    uint8_t leagueRank[L_COUNT];
    for (int oi = 0; oi < L_COUNT; oi++) leagueRank[order[oi]] = (uint8_t)oi;

    // Decide eligibility from the public (broadcast-delayed) feed before
    // building any featured slots, score snaps or late-game peeks.
    const time_t wallNow = wallNowOverride ? wallNowOverride : time(nullptr);
    bool playing = false, topPlaying = false, marqueePlaying = false, spotlightPlaying = false;
    bool favoritePlaying = false, favoriteOnBreak = false, focusOnIntermission = false;
    int stoppedRank = 0, playingRank = -1, altRank = -1;
    const GameInfo* flashing = nullptr;
    auto freshLive = [&](const GameInfo& g) {
      return !g.syncing && g.observedMs && !scoresExpired(now, g.observedMs, true);
    };
    auto available = [&](const GameInfo& g) {
      return g.state == GS_LIVE && !stopped(g) && freshLive(g);
    };
    auto cycleAvailable = [&](const GameInfo& g) {
      return (g.state == GS_LIVE || (g.state == GS_BREAK && g.league != L_PGA)) && freshLive(g);
    };
    auto isFreshFinal = [&](const GameInfo& g) {
      return isFreshFinalWindow(g, now) && !finalAlreadyShown(g.key);
    };
    bool hasTodayUpcoming = false;
    for (const auto& g : games) {
      if (g.state == GS_PRE && isPrimaryGame(g) && isSameLocalDay(g.startEpoch, wallNow))
        hasTodayUpcoming = true;
      if (stopped(g) && rules.featured(g)) {
        const int rank = rules.rank(g);
        if (rank > stoppedRank) { stoppedRank = rank; flashing = nullptr; }
        if (g.lastScoreChangeMs && now - g.lastScoreChangeMs < SCORE_FLASH_MS &&
            rank == stoppedRank && (!flashing || strEq(curKey, g.key))) flashing = &g;
      }
      if (available(g) && rules.rank(g) > playingRank) playingRank = rules.rank(g);
    }
    for (const auto& g : games) {
      if (stoppedRank > 0 && rules.rank(g) < stoppedRank && cycleAvailable(g) && rules.rank(g) > altRank)
        altRank = rules.rank(g);
    }
    const int effectiveAltRank = playingRank >= stoppedRank ? playingRank : (altRank > playingRank ? altRank : playingRank);
    // A lower-tier marquee/spotlight break can never interrupt a higher playing tier.
    // If no live alternative qualifies, non-favorite focus timeouts may cycle today's upcoming games.
    const bool focusStopped = stoppedRank > 0 && stoppedRank >= playingRank;
    const bool handoff = focusStopped && effectiveAltRank >= 0 && !flashing;
    const bool handoffToLower = handoff && playingRank < stoppedRank;
    const bool handoffToUpcoming = focusStopped && !handoff && !flashing && !discovering &&
                                   stoppedRank < 4 && hasTodayUpcoming;
    auto eligible = [&](const GameInfo& g) {
      if (isFreshFinal(g)) return true;
      if (!focusStopped) return playingRank < 0 || !stopped(g) || !rules.featured(g);
      if (flashing) return &g == flashing;
      if (handoffToUpcoming) return false;
      if (!handoff) return stopped(g) && rules.rank(g) == stoppedRank;
      if (handoffToLower) return rules.rank(g) < stoppedRank && cycleAvailable(g);
      return available(g);
    };
    favoriteOnBreak = handoffToLower && stoppedRank == 4;
    for (const auto& g : games) {
      if (!eligible(g)) continue;
      if (g.state == GS_LIVE) {
        playing = true;
        if (rules.top(g)) topPlaying = true;
        else if (rules.marquee(g)) marqueePlaying = true;
        else if (rules.spotlight(g)) spotlightPlaying = true;
        if (g.isFavorite) favoritePlaying = true;
      } else if (isIntermission(g)) {
        if (g.isFavorite) favoriteOnBreak = true;
        if (rules.featured(g)) focusOnIntermission = true;
      }
    }
    const bool cover = (favoriteOnBreak && !favoritePlaying && playing) || handoffToLower || handoffToUpcoming;
    const bool resumed = coveringIntermission && !cover && (favoritePlaying || playingRank > 0);
    coveringIntermission = cover;
    const bool favoritesOnly = favoritePlaying &&
        (favoriteOnBreak || resumed || (discovering && !showingLive && !forceNext));
    featPlaying.clear();
    featPaused.clear();
    featBreak.clear();
    otherLive.clear();
    freshTopFinal.clear();
    freshFeatFinal.clear();
    freshOtherFinal.clear();
    for (int i = 0; i < (int)games.size(); i++) {
      const auto& g = games[i];
      if (!eligible(g)) continue;
      if (isFreshFinal(g)) {
        if (rules.top(g)) freshTopFinal.push_back(i);
        else if (rules.featured(g)) freshFeatFinal.push_back(i);
        else freshOtherFinal.push_back(i);
        continue;
      }
      // Filter before dwell, score snaps and thriller peeks. A numerical
      // excitement score can never put a lower group into this cycle.
      if (topPlaying && !coveringIntermission && (g.state != GS_LIVE || !rules.top(g))) continue;
      if (favoritesOnly && (!g.isFavorite || g.state != GS_LIVE)) continue;
      // Focus intermissions and golf round breaks sit out while live play runs.
      // Cycling scores (regular live slate or covering a focus break) include halftime, quarter and timeout games.
      const bool focusIntermission = coveringIntermission
          ? (stoppedRank > 0 ? rules.rank(g) >= stoppedRank : g.isFavorite)
          : rules.featured(g);
      if (playing && isIntermission(g) && (focusIntermission || g.league == L_PGA)) continue;
      if (coveringIntermission && (focusIntermission || (g.league == L_PGA && g.state != GS_LIVE))) continue;
      if (g.state != GS_LIVE && g.state != GS_BREAK) continue;
      // Keep strict tier precedence: Favorites/shared NFL > Marquee > Spotlight > Ordinary.
      const bool inFocusTier = rules.top(g) ||
                               (!topPlaying && rules.marquee(g)) ||
                               (!topPlaying && !marqueePlaying && rules.spotlight(g));
      if (inFocusTier && !coveringIntermission) {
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
    const bool hasFreshMarqueeFinal = std::any_of(freshFeatFinal.begin(), freshFeatFinal.end(),
                                                  [&](int idx) { return rules.marquee(games[idx]); });
    const bool showingFreshFeatFinal = !freshFeatFinal.empty() && !topPlaying &&
                                       (!marqueePlaying || hasFreshMarqueeFinal);

    // When no primary games are live and only a few mid-majors (< MIN_LIVE_FILL_GAMES)
    // are underway (e.g. noon tip-offs), cycle those live mid-majors alongside primary
    // upcoming games rather than locking onto just a couple games.
    bool sparseMidMajorOnly = !discovering && !handoff && !handoffToUpcoming && focusTotalCount == 0 &&
                              freshTopFinal.empty() && !showingFreshFeatFinal &&
                              !otherLive.empty() && otherLive.size() < MIN_LIVE_FILL_GAMES;
    if (sparseMidMajorOnly) {
      for (int i : otherLive) {
        if (isPrimaryGame(games[i])) {
          sparseMidMajorOnly = false;
          break;
        }
      }
    }
    const bool breakCover = handoffToLower || handoffToUpcoming ||
                            (focusOnIntermission && focusTotalCount == 0 && !otherLive.empty());
    const bool sparseBreakUpcoming = !discovering && breakCover && otherLive.size() < MIN_LIVE_FILL_GAMES;
    const bool mixedUpcomingMode = sparseMidMajorOnly || sparseBreakUpcoming;

    // A scheduled game and its live score share a key, but need separate
    // turns. Start a fresh pass when the first game starts, the last ends,
    // or rotation switches between mixed-upcoming mode and pure live.
    const bool hasLive = focusTotalCount > 0 || !otherLive.empty() || handoffToUpcoming;
    if (resetToStart || showingLive != hasLive || showingMixed != mixedUpcomingMode ||
        (resumed && freshTopFinal.empty())) {
      showingLive = hasLive;
      showingMixed = mixedUpcomingMode;
      seenCount = 0;
      peeksShown = 0;
      if (resetToStart || !showingFinal) {
        curKey[0] = '\0';
        showingFinal = false;
      }
    }

    cycle.clear();
    int breakCards = 0;
    bool allowScoreSnap = false;
    const uint32_t focusFinalDwell = hasLive
        ? (baseDwellMs > FRESH_FINAL_HOLD_MS ? baseDwellMs : FRESH_FINAL_HOLD_MS)
        : 45000UL;
    const uint32_t otherFinalDwell = baseDwellMs > 10000UL ? baseDwellMs : 10000UL;

    auto appendIdleTiers = [&](bool mixedWithLive, bool todayOnly = false) {
      auto finalDwellMs = [&](const GameInfo& g) -> uint32_t {
        if (g.state == GS_FINAL && g.wentFinalMs != 0) {
          uint32_t age = now - g.wentFinalMs;
          if (age < 60000UL) return baseDwellMs > 45000UL ? baseDwellMs : 45000UL;
          if (age < 300000UL) return baseDwellMs > 30000UL ? baseDwellMs : 30000UL;
        }
        return baseDwellMs;
      };

      const bool todayGamesStarted = std::any_of(games.begin(), games.end(), [&](const GameInfo& g) {
        if (g.state != GS_FINAL) return false;
        if (mixedWithLive && !isPrimaryGame(g)) return false;
        return isSameLocalDay(g.startEpoch, wallNow);
      });
      auto showFinal = [&](const GameInfo& g) -> bool {
        if (mixedWithLive || g.state != GS_FINAL || isFreshFinal(g)) return false;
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
          else if (!todayOnly) favFuturePre.push_back(i);
        }
      }
      std::sort(favTodayPre.begin(), favTodayPre.end(),
                [&](int a, int b) { return games[a].startEpoch < games[b].startEpoch; });
      for (int i : favTodayPre) cycle.push_back({i, baseDwellMs});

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
          if (mixedWithLive && !isPrimaryGame(g)) continue;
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
          cycle.push_back({i, baseDwellMs});
          preCount++;
        }
      }

      if (!todayOnly) {
        // Tiers 3 and 4: future favorites, then other games if the schedule is short.
        std::sort(favFuturePre.begin(), favFuturePre.end(),
                  [&](int a, int b) { return games[a].startEpoch < games[b].startEpoch; });
        for (int i : favFuturePre) cycle.push_back({i, baseDwellMs});

        // Show future non-favorite games when today/finals/favorites aren't already a busy slate (<16 cards).
        if (cycle.size() < 16) {
          futureIdxs.clear();
          for (int i = 0; i < (int)games.size(); i++) {
            const auto& g = games[i];
            if (g.isFavorite || g.state != GS_PRE) continue;
            if (mixedWithLive && !isPrimaryGame(g)) continue;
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
            cycle.push_back({i, baseDwellMs});
          }
        }
      }

      if (!mixedWithLive && cycle.size() <= 4) {
        uint32_t d = smallCycleDwell(baseDwellMs, cycle.size());
        for (auto& sl : cycle)
          if (sl.dwellMs < d) sl.dwellMs = d;
      }
    };

    if (!freshTopFinal.empty()) {
      // Newly finished favorite/top game always flashes FINAL before moving on.
      for (int i : freshTopFinal) cycle.push_back({i, focusFinalDwell});
    } else if (showingFreshFeatFinal) {
      // Newly finished marquee or spotlight game flashes FINAL before yielding to other games.
      for (int i : freshFeatFinal) {
        if (marqueePlaying && !rules.marquee(games[i])) continue;
        cycle.push_back({i, focusFinalDwell});
      }
    } else if (focusActiveCount > 0) {
      // Check if an active big game is itself in crunch time; if not, allow a brief peek at a 1-possession <=2m thriller.
      bool focusInCrunch = false;
      for (int i : featPlaying)
        if (games[i].isCrunchTime) focusInCrunch = true;
      int thrillerIdx = -1;
      if (!focusInCrunch) {
        for (int i : otherLive) {
          if (rules.boost[games[i].league] && isExtremeCrunch(games[i])) {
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
        if (games[idx].league == L_PGA && !otherLive.empty()) {
          // Golf can run all day. Use the longer dominant and shared dwells
          // while still rotating regular live games.
          cycle.push_back({idx, isMajor(games[idx]) ? domDwell : dualDwell});
          for (int other : otherLive) cycle.push_back({other, baseDwellMs});
        } else if (thrillerIdx >= 0) {
          cycle.push_back({idx, domDwell});
          cycle.push_back({thrillerIdx, 6000UL});
        } else {
          cycle.push_back({idx, 60000UL});
        }
      } else {
        // CASE 2: Multiple big games live.
        allowScoreSnap = true;
        size_t majors = 0;
        for (int i : featPlaying) if (isMajor(games[i])) ++majors;
        if (!featPlaying.empty()) {
          // Peers share time equally. A game in timeout gets a short check.
          // Golf majors get longer turns only within the lower featured group.
          for (int i : featPlaying) {
            uint32_t d = featPlaying.size() == 1 ? domDwell : dualDwell;
            if (majors && !isMajor(games[i])) d = checkDwell;
            else if (majors == 1 && featPlaying.size() > 1) d = domDwell;
            else if (!topPlaying && !majors && (games[i].isCrunchTime || games[i].isUpsetAlert))
              d = (d + 4000UL > 32000UL) ? 32000UL : (d + 4000UL);
            cycle.push_back({i, d});
          }
          for (int i : featPaused) cycle.push_back({i, checkDwell});
          for (int i : featBreak) cycle.push_back({i, checkDwell});
        } else {
          uint32_t toDwell = baseDwellMs * 2 < 14000UL ? 14000UL : baseDwellMs * 2;
          if (toDwell > 24000UL) toDwell = 24000UL;
          for (int i : featPaused) cycle.push_back({i, toDwell});
          for (int i : featBreak) cycle.push_back({i, baseDwellMs});
        }
        if (thrillerIdx >= 0) cycle.push_back({thrillerIdx, 6000UL});
      }
    } else if (!featBreak.empty()) {
      // Featured delays, golf breaks, or a slate with no active play.
      uint32_t brkDwell = (baseDwellMs * 4UL) / 3UL;
      if (brkDwell > 15000UL) brkDwell = 15000UL;
      bool hasFavBreak = false;
      for (int i : featBreak) {
        if (games[i].isFavorite) hasFavBreak = true;
        cycle.push_back({i, brkDwell});
      }
      breakCards = (int)cycle.size();
      for (int idx : otherLive) {
        uint32_t d = baseDwellMs;
        if (games[idx].isCrunchTime || games[idx].isUpsetAlert) {
          d = baseDwellMs + 2500UL;
          if (d > 11000UL) d = 11000UL;
        }
        cycle.push_back({idx, d});
      }
      if (!discovering && !hasFavBreak && otherLive.size() < MIN_LIVE_FILL_GAMES) {
        appendIdleTiers(true, true);
      }
      if (cycle.size() <= 2) {
        uint32_t d = smallCycleDwell(baseDwellMs, cycle.size());
        for (auto& sl : cycle)
          if (sl.dwellMs < d) sl.dwellMs = d;
      }
    } else if (!otherLive.empty() || !freshOtherFinal.empty()) {
      // Regular live games: hold 2-3 game slates longer, weight primary games above mid-major
      // filler, and keep break handoffs snappy while adding today's upcoming games if sparse.
      for (int i : freshOtherFinal) {
        uint32_t d = otherLive.empty()
            ? (baseDwellMs > FRESH_FINAL_HOLD_MS ? baseDwellMs : FRESH_FINAL_HOLD_MS)
            : otherFinalDwell;
        cycle.push_back({i, d});
      }
      size_t primaryLiveCount = 0;
      for (int i : otherLive) {
        if (isPrimaryGame(games[i])) ++primaryLiveCount;
      }
      const bool mixedPrimaryAndMid = !breakCover && primaryLiveCount > 0 && primaryLiveCount < otherLive.size();
      const bool smallRegularLive = !breakCover && !sparseMidMajorOnly && freshOtherFinal.empty() &&
                                    otherLive.size() >= 2 && otherLive.size() <= 3;
      const uint32_t smallDwell = smallCycleDwell(baseDwellMs, otherLive.size());
      const uint32_t primaryWeightedDwell = smallCycleDwell(baseDwellMs, primaryLiveCount <= 2 ? 2 : primaryLiveCount);
      for (int i : otherLive) {
        uint32_t d = baseDwellMs;
        if (mixedPrimaryAndMid && isPrimaryGame(games[i]) && primaryLiveCount <= 3) {
          d = primaryWeightedDwell;
        } else if (smallRegularLive && !mixedPrimaryAndMid) {
          d = smallDwell;
        }
        if (!breakCover && rules.boost[games[i].league] && (games[i].isCrunchTime || games[i].isUpsetAlert)) {
          uint32_t cap = d > 12000UL ? (baseDwellMs > 30000UL ? baseDwellMs : 30000UL) : 12000UL;
          d += 3000UL;
          if (d > cap) d = cap;
        }
        cycle.push_back({i, d});
      }
      if (sparseMidMajorOnly) appendIdleTiers(true, false);
      else if (sparseBreakUpcoming) appendIdleTiers(true, true);
    } else if (handoffToUpcoming) {
      // Non-favorite focus game in confirmed timeout with no other live games:
      // cycle today's primary upcoming schedule until play resumes.
      appendIdleTiers(true, true);
    } else if (discovering) {
      return false;  // Never start an idle pass from an incomplete schedule.
    } else {
      // Only the idle rotation (or sparse mixed/break modes above) includes schedules and finals.
      appendIdleTiers(false, false);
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

    // A lone game's intermission, return, or transition to FINAL each get a fresh interval.
    if (pos >= 0 && (showingBreak != (games[cycle[pos].idx].state == GS_BREAK) ||
                     (!showingFinal && isFreshFinal(games[cycle[pos].idx])))) {
      slotStart = now;
    }

    int snapPos = -1;
    if (pos >= 0 && !forceNext && allowScoreSnap && (now - slotStart) >= 6000UL) {
      for (int k = 0; k < (int)cycle.size(); ++k) {
        if (k == pos) continue;
        const auto& g = games[cycle[k].idx];
        if (g.lastScoreChangeMs && g.lastScoreChangeMs != lastSnapScoreMs && (now - g.lastScoreChangeMs) < 3500UL &&
            rules.featured(g) && (cycle.size() == 2 || !seenThisPass(g.key))) {
          snapPos = k;
          lastSnapScoreMs = g.lastScoreChangeMs;
          break;
        }
      }
    }

    const int count = (int)cycle.size();
    if (pos < 0 || snapPos >= 0 || forceNext || now - slotStart >= cycle[pos].dwellMs) {
      if (curKey[0]) {
        remember(curKey, games);
        if (showingFinal) markFinalShown(curKey, games);
      }
      int next = snapPos;
      // Continue after the current game, skipping cards already displayed even
      // if a poll moved them. Freshly finished games get their FINAL turn even
      // if they were already shown earlier while live.
      for (int step = 1; next < 0 && step <= count; ++step) {
        int k = (pos + step) % count;
        const auto& cand = games[cycle[k].idx];
        if (!seenThisPass(cand.key) || isFreshFinal(cand)) next = k;
      }
      if (next < 0) {
        seenCount = 0;
        next = pos == 0 && count > 1 ? 1 : 0;
      } else if (breakCards && next >= breakCards && peeksShown >= 3) {
        // Return to the featured games after three checks. Keep the rest of
        // the pass intact even if a sweep reordered the games during a delay.
        for (int i : featBreak) forget(games[i].key);
        next = 0;
      }
      peeksShown = breakCards && next >= breakCards ? peeksShown + 1 : 0;
      pos = next;
      slotStart = now;
    }

    out = games[cycle[pos].idx];
    showingBreak = out.state == GS_BREAK;
    showingFinal = isFreshFinal(out);
    curDwellMs = cycle[pos].dwellMs;
    copyStr(curKey, sizeof(curKey), out.key);
    curPos = pos;
    slotElapsed = now - slotStart;
    if (slotDwellOut) *slotDwellOut = cycle[pos].dwellMs;
    return true;
  }

  static bool hasLiveImportant(const std::vector<GameInfo>& games) {
    for (auto& g : games) {
      if (g.state != GS_LIVE && g.state != GS_BREAK) continue;
      if (g.isFavorite || g.isPrimetime || (g.league != L_PGA && (g.awayRank || g.homeRank)) ||
          g.league == L_NFL || g.league == L_WNBA)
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
