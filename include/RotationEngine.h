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

// Playing games take precedence over recaps. When all team games are on
// break, interleave their scores with the day's results and remaining starts.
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
  static constexpr size_t SHORT_BREAK_CARDS = 3;
  static constexpr uint32_t HALFTIME_RECAP_MS = 60000;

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

  bool showingRecap = false;
  bool showingCoverage = false;
  bool showingPin = false;
  ScoreboardDay day;

  // Every sweep can reorder or replace games. A short return to live play
  // must not rewind the list of scores seen during earlier breaks.
  struct History {
    char keys[MAX_SLOTS][sizeof(GameInfo::key)];
    size_t count = 0;

    void clear() { count = 0; }

    bool contains(const char* key) const {
      for (size_t i = 0; i < count; ++i)
        if (strEq(keys[i], key)) return true;
      return false;
    }

    void add(const char* key, const std::vector<GameInfo>& games) {
      if (strEmpty(key) || contains(key)) return;
      if (count < MAX_SLOTS) {
        copyStr(keys[count++], sizeof(keys[0]), key);
        return;
      }
      // Reclaim only a departed key. Every remaining board entry still
      // fits, even if a full 52-game slate changes partway through a pass.
      for (auto& prior : keys) {
        if (std::none_of(games.begin(), games.end(), [&](const GameInfo& g) { return strEq(g.key, prior); })) {
          copyStr(prior, sizeof(prior), key);
          return;
        }
      }
    }

    void erase(const char* key) {
      for (size_t i = 0; i < count; ++i) {
        if (!strEq(keys[i], key)) continue;
        --count;
        if (i != count) memcpy(keys[i], keys[count], sizeof(keys[i]));
        return;
      }
    }
  };
  History regularPass, shownFinals;
  RecapHistory coveragePass;

  // Byte indices leave room for the recap history without allocating
  // memory on the display thread.
  static_assert(MAX_SLOTS <= 255, "rotation index capacity");
  using Indices = FixedList<uint8_t, MAX_SLOTS>;
  Indices featPlaying, featPaused, featBreak, otherLive;
  Indices freshTopFinal, freshFeatFinal, freshOtherFinal;
  Indices favTodayPre, favFuturePre, preIdxs, futureIdxs;
  FixedList<Slot, MAX_SLOTS> cycle;

  static bool isIntermission(const GameInfo& g) {
    // Golf reports a round break or suspension through tournament status.
    return g.state == GS_BREAK && !strEq(g.statusText, "DELAY");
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
    if (g.state != GS_LIVE || g.inTimeout || confirmedStoppage(g) || g.league == L_MLB || g.league == L_PGA) return false;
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
          if (resetToStart) {
            regularPass.clear();
            coveragePass.clear();
          }
          showingPin = true;
          showingBreak = games[i].state == GS_BREAK;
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

    const bool unpinned = showingPin && !forceNext;
    showingPin = false;
    if (unpinned) curKey[0] = '\0';

    for (const auto& g : games) {
      if (g.state == GS_LIVE || g.state == GS_BREAK) shownFinals.erase(g.key);
    }
    bool finishedHold = false;
    if (showingFinal && curKey[0]) {
      const bool anyLiveNow = std::any_of(games.begin(), games.end(), inLiveSlate);
      uint32_t limit = curDwellMs;
      const uint32_t liveFinalCap = baseDwellMs > FRESH_FINAL_HOLD_MS ? baseDwellMs : FRESH_FINAL_HOLD_MS;
      if (anyLiveNow && limit > liveFinalCap) limit = liveFinalCap;
      if (resetToStart || forceNext || (limit > 0 && now - slotStart >= limit)) {
        shownFinals.add(curKey, games);
        showingFinal = false;
        finishedHold = true;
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
    const time_t previousDay = day.start;
    day.update(wallNow);
    if (resetToStart || previousDay != day.start) {
      coveragePass.clear();
    }
    bool playing = false, topPlaying = false, marqueePlaying = false;
    bool favoritePlaying = false, favoriteOnBreak = false, focusOnIntermission = false;
    int stoppedRank = 0, playingRank = -1, altRank = -1;
    const GameInfo* flashing = nullptr;
    auto usable = [&](const GameInfo& g) {
      return !g.syncing && !scoresExpired(now, g.observedMs, true);
    };
    auto freshLive = [&](const GameInfo& g) {
      return g.observedMs && usable(g);
    };
    auto available = [&](const GameInfo& g) {
      return g.state == GS_LIVE && !confirmedStoppage(g) && freshLive(g);
    };
    auto cycleAvailable = [&](const GameInfo& g) {
      return inLiveSlate(g) && freshLive(g);
    };
    auto isFreshFinal = [&](const GameInfo& g) {
      return !g.syncing && !g.finalPending && isFreshFinalWindow(g, now) && !shownFinals.contains(g.key);
    };
    auto dayCard = [&](const GameInfo& g) {
      return (g.state == GS_FINAL || (g.state == GS_PRE && g.startEpoch >= wallNow)) &&
             !g.syncing && !g.finalPending && day.contains(g.startEpoch) && isPrimaryGame(g);
    };
    bool hasDayCards = false, teamBreak = false, activePlay = false;
    for (const auto& g : games) {
      if (dayCard(g)) hasDayCards = true;
      if (g.state == GS_BREAK && g.league != L_PGA && usable(g)) teamBreak = true;
      if (g.state == GS_LIVE && !confirmedStoppage(g) && usable(g)) activePlay = true;
      if (confirmedStoppage(g) && rules.featured(g) && usable(g)) {
        const int rank = rules.rank(g);
        if (rank > stoppedRank) { stoppedRank = rank; flashing = nullptr; }
        if (g.lastScoreChangeMs && now - g.lastScoreChangeMs < SCORE_FLASH_MS &&
            rank == stoppedRank && (!flashing || strEq(curKey, g.key))) flashing = &g;
      }
      if (available(g) && rules.rank(g) > playingRank) playingRank = rules.rank(g);
    }
    // A farewell already on screen during an intermission must not keep a
    // returning game off screen for the remainder of its extended hold.
    if (showingRecap && activePlay && showingFinal) {
      shownFinals.add(curKey, games);
      showingFinal = false;
    }
    for (const auto& g : games) {
      if (stoppedRank > 0 && rules.rank(g) < stoppedRank && cycleAvailable(g) && rules.rank(g) > altRank)
        altRank = rules.rank(g);
    }
    const int effectiveAltRank = playingRank >= stoppedRank ? playingRank : (altRank > playingRank ? altRank : playingRank);
    // A clock that merely stopped moving is still live. Only a released
    // intermission opens the recap, and live play takes it back immediately.
    const bool allOnBreak = !discovering && teamBreak && !activePlay && !flashing;
    const bool focusStopped = stoppedRank > 0 && stoppedRank >= playingRank;
    const bool handoff = !allOnBreak && focusStopped && effectiveAltRank >= 0 && !flashing;
    const bool handoffToLower = handoff && playingRank < stoppedRank;
    const bool handoffToDay = !allOnBreak && focusStopped && !handoff && !flashing && !discovering &&
                              stoppedRank < 4 && hasDayCards;
    auto eligible = [&](const GameInfo& g) {
      if (isFreshFinal(g)) return true;
      if (!inLiveSlate(g)) return false;
      if (allOnBreak) return g.state == GS_BREAK && usable(g);
      if (!discovering && activePlay && !usable(g)) return false;
      if (!focusStopped) return playingRank < 0 || !confirmedStoppage(g) || !rules.featured(g);
      if (flashing) return &g == flashing;
      if (handoffToDay) return false;
      if (!handoff) return confirmedStoppage(g) && rules.rank(g) == stoppedRank;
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
        if (g.isFavorite) favoritePlaying = true;
      } else if (isIntermission(g)) {
        if (g.isFavorite) favoriteOnBreak = true;
        if (rules.featured(g)) focusOnIntermission = true;
      }
    }
    const bool cover = (favoriteOnBreak && !favoritePlaying && playing) || handoffToLower || handoffToDay;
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
      if (allOnBreak) {
        featBreak.push_back(i);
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

    // Start a pass with real play even when a paused game has a higher
    // excitement score. Make ties deterministic across feed reshuffles.
    auto liveOrder = [&](int a, int b) {
      const bool aPlaying = games[a].state == GS_LIVE && !confirmedStoppage(games[a]);
      const bool bPlaying = games[b].state == GS_LIVE && !confirmedStoppage(games[b]);
      if (aPlaying != bPlaying) return aPlaying;
      if (games[a].priority != games[b].priority) return games[a].priority > games[b].priority;
      if (leagueRank[games[a].league] != leagueRank[games[b].league])
        return leagueRank[games[a].league] < leagueRank[games[b].league];
      if (games[a].startEpoch != games[b].startEpoch) return games[a].startEpoch < games[b].startEpoch;
      return strcmp(games[a].key, games[b].key) < 0;
    };
    std::sort(otherLive.begin(), otherLive.end(), liveOrder);
    if (allOnBreak) {
      std::sort(featBreak.begin(), featBreak.end(), [&](int a, int b) {
        if (rules.rank(games[a]) != rules.rank(games[b])) return rules.rank(games[a]) > rules.rank(games[b]);
        return liveOrder(a, b);
      });
    }

    size_t focusActiveCount = featPlaying.size() + featPaused.size();
    size_t focusTotalCount = focusActiveCount + featBreak.size();
    const bool hasFreshMarqueeFinal = std::any_of(freshFeatFinal.begin(), freshFeatFinal.end(),
                                                  [&](int idx) { return rules.marquee(games[idx]); });
    const bool showingFreshFeatFinal = !freshFeatFinal.empty() && !topPlaying &&
                                       (!marqueePlaying || hasFreshMarqueeFinal);

    // When no primary games are live and only a few mid-majors (< MIN_LIVE_FILL_GAMES)
    // are underway (e.g. noon tip-offs), cycle those live mid-majors alongside primary
    // upcoming games rather than locking onto just a couple games.
    bool sparseMidMajorOnly = !discovering && !handoff && !handoffToDay && focusTotalCount == 0 &&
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
    const bool breakCover = handoffToLower || handoffToDay ||
                            (focusOnIntermission && focusTotalCount == 0 && !otherLive.empty());
    const bool sparseBreakUpcoming = !discovering && breakCover && otherLive.size() < MIN_LIVE_FILL_GAMES;
    const bool mixedUpcomingMode = sparseMidMajorOnly || sparseBreakUpcoming;

    // A scheduled game and its live score share a key but get separate
    // turns. Keep break coverage progress independent of these transitions.
    const bool hasLive = focusTotalCount > 0 || !otherLive.empty() || handoffToDay;
    const bool coverage = allOnBreak || breakCover;
    const bool enteringRecap = allOnBreak && !showingRecap;
    const bool restart = (showingRecap || (showingCoverage && !coverage)) && activePlay;
    auto seen = [&](const char* key) {
      return coverage ? coveragePass.contains(key) : regularPass.contains(key);
    };
    if (resetToStart || showingLive != hasLive || showingMixed != mixedUpcomingMode ||
        showingRecap != allOnBreak || showingCoverage != coverage ||
        (resumed && freshTopFinal.empty())) {
      if (resetToStart || showingLive != hasLive || (!coverage && !showingCoverage)) regularPass.clear();
      showingLive = hasLive;
      showingMixed = mixedUpcomingMode;
      showingRecap = allOnBreak;
      showingCoverage = coverage;
      peeksShown = 0;
      if (resetToStart || !showingFinal) {
        curKey[0] = '\0';
        showingFinal = false;
      }
    }

    cycle.clear();
    int breakCards = 0;
    size_t checkInAfter = SHORT_BREAK_CARDS;
    bool allowScoreSnap = false;
    const uint32_t focusFinalDwell = hasLive
        ? (baseDwellMs > FRESH_FINAL_HOLD_MS ? baseDwellMs : FRESH_FINAL_HOLD_MS)
        : 45000UL;
    const uint32_t otherFinalDwell = baseDwellMs > 10000UL ? baseDwellMs : 10000UL;

    // Recaps use the configured dwell without small-slate or idle extensions.
    auto appendDayCards = [&](bool includeFinals) {
      preIdxs.clear();
      for (size_t i = 0; i < games.size(); ++i) {
        const auto& g = games[i];
        if (dayCard(g) && (includeFinals || g.state == GS_PRE) && !isFreshFinal(g))
          preIdxs.push_back(i);
      }
      std::sort(preIdxs.begin(), preIdxs.end(), [&](int a, int b) {
        const auto& x = games[a];
        const auto& y = games[b];
        if (x.state != y.state) return x.state == GS_FINAL;
        if (x.isFavorite != y.isFavorite) return x.isFavorite;
        if (x.league != y.league) return leagueRank[x.league] < leagueRank[y.league];
        if (x.state == GS_FINAL && x.priority != y.priority) return x.priority > y.priority;
        if (x.startEpoch != y.startEpoch)
          return x.state == GS_FINAL ? x.startEpoch > y.startEpoch : x.startEpoch < y.startEpoch;
        return strcmp(x.key, y.key) < 0;
      });
      for (int i : preIdxs) cycle.push_back({i, baseDwellMs});
    };

    auto appendIdleTiers = [&](bool mixedWithLive) {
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
          else favFuturePre.push_back(i);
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
          const bool golfBreak = !mixedWithLive && games[i].league == L_PGA && games[i].state == GS_BREAK;
          if (!games[i].isFavorite && games[i].league == (LeagueId)li && (showFinal(games[i]) || golfBreak)) {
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
    } else if (allOnBreak && !freshOtherFinal.empty()) {
      // A game that just finished still gets its one farewell turn.
      for (int i : freshOtherFinal) cycle.push_back({i, otherFinalDwell});
    } else if (allOnBreak) {
      // Give long intermissions about a minute of results. If any game is
      // on a short quarter or inning break, keep the quicker check-ins.
      bool longBreak = true;
      for (int i : featBreak) {
        const auto& g = games[i];
        if (!g.isHalftime && g.league != L_NHL && !strEq(g.statusText, "HALF") &&
            !strEq(g.statusText, "DELAY")) longBreak = false;
        cycle.push_back({i, baseDwellMs});
      }
      if (longBreak && baseDwellMs && HALFTIME_RECAP_MS / baseDwellMs > checkInAfter)
        checkInAfter = HALFTIME_RECAP_MS / baseDwellMs;
      breakCards = (int)cycle.size();
      appendDayCards(true);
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
      } else if (favoritePlaying) {
        // Eligibility already handles confirmed breaks. A soft timeout hint
        // or a score in another game must not shorten a favorite's turn.
        for (int i : featPlaying) cycle.push_back({i, dualDwell});
        for (int i : featPaused) cycle.push_back({i, dualDwell});
      } else {
        // Other featured games can still jump to a new score.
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
      // Featured delays alongside live games, or incomplete startup data.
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
        appendDayCards(false);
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
        const bool paused = games[i].state == GS_BREAK || confirmedStoppage(games[i]);
        if (!paused && mixedPrimaryAndMid && isPrimaryGame(games[i]) && primaryLiveCount <= 3) {
          d = primaryWeightedDwell;
        } else if (!paused && smallRegularLive && !mixedPrimaryAndMid) {
          d = smallDwell;
        }
        if (!paused && !breakCover && rules.boost[games[i].league] && (games[i].isCrunchTime || games[i].isUpsetAlert)) {
          uint32_t cap = d > 12000UL ? (baseDwellMs > 30000UL ? baseDwellMs : 30000UL) : 12000UL;
          d += 3000UL;
          if (d > cap) d = cap;
        }
        cycle.push_back({i, d});
      }
      if (sparseBreakUpcoming) appendDayCards(false);
      else if (sparseMidMajorOnly) appendIdleTiers(true);
    } else if (handoffToDay) {
      appendDayCards(true);
    } else if (discovering) {
      return false;  // Never start an idle pass from an incomplete schedule.
    } else {
      // Only the idle rotation (or sparse mixed/break modes above) includes schedules and finals.
      appendIdleTiers(false);
    }

    if (!breakCards) peeksShown = 0;
    if (hasMultiple) *hasMultiple = cycle.size() > 1;
    if (cycle.empty()) {
      if (slotDwellOut) *slotDwellOut = baseDwellMs;
      return false;
    }

    auto revisitBreaks = [&]() {
      for (int i = 0; i < breakCards; ++i) {
        const char* key = games[cycle[i].idx].key;
        if (coverage) coveragePass.erase(key);
        else regularPass.erase(key);
      }
      peeksShown = 0;
    };
    const bool startBreaks = breakCards && (enteringRecap || finishedHold || unpinned);
    if (startBreaks) revisitBreaks();
    int pos = -1;
    if (!resetToStart && !startBreaks) {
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
            rules.featured(g) && (cycle.size() == 2 || !seen(g.key))) {
          snapPos = k;
          lastSnapScoreMs = g.lastScoreChangeMs;
          break;
        }
      }
    }

    const int count = (int)cycle.size();
    if (pos < 0 || snapPos >= 0 || forceNext || now - slotStart >= cycle[pos].dwellMs) {
      if (showingFinal) shownFinals.add(curKey, games);
      int next = snapPos;
      if (restart) {
        for (int k = 0; k < count; ++k) {
          const auto& g = games[cycle[k].idx];
          if (g.state == GS_LIVE && !confirmedStoppage(g)) { next = k; break; }
        }
      }
      // Continue after the current game, skipping cards already displayed even
      // if a poll moved them. Freshly finished games get their FINAL turn even
      // if they were already shown earlier while live.
      auto nextUnseen = [&](int after) {
        int best = -1, bestRecency = RecapHistory::CAPACITY + 1;
        for (int step = 1; step <= count; ++step) {
          const int k = (after + step) % count;
          if (k == pos) continue;
          const auto& cand = games[cycle[k].idx];
          if (isFreshFinal(cand)) return k;
          if (seen(cand.key)) continue;
          if (!coverage || k < breakCards) return k;
          const int age = coveragePass.order(cand.key);
          if (!age) return k;
          if (age < bestRecency) { best = k; bestRecency = age; }
        }
        return best;
      };
      // A sweep can insert finals ahead of the current card. Start with
      // the highest-ranked unseen result so schedules stay behind finals.
      // A reordered check-in also needs to visit every paused game.
      if (next < 0) next = nextUnseen(allOnBreak || pos < breakCards ? -1 : pos);
      if (next < 0) {
        if (allOnBreak && breakCards && breakCards < count) {
          // A new pass also covers results that rotated out of the cache.
          // Keep recency, and don't repeat a check-in that just finished.
          coveragePass.restartPass();
          if (pos >= 0 && pos < breakCards)
            for (int i = 0; i < breakCards; ++i) coveragePass.add(games[cycle[i].idx].key);
        } else if (coverage) {
          // A temporary handoff to a smaller live slate can't rewind finals.
          for (const auto& slot : cycle) coveragePass.erase(games[slot.idx].key);
        } else regularPass.clear();
        next = count == 1 ? 0 : nextUnseen(-1);
      } else if (breakCards && next >= breakCards && peeksShown >= checkInAfter) {
        revisitBreaks();
        next = 0;
      }
      peeksShown = breakCards && next >= breakCards ? peeksShown + 1 : 0;
      pos = next;
      slotStart = now;
      // Record on entry so a restart or pin midway through this card can't
      // cause it to be presented again at the start of the next break.
      if (coverage) coveragePass.add(games[cycle[pos].idx].key);
      else regularPass.add(games[cycle[pos].idx].key, games);
    }

    out = games[cycle[pos].idx];
    showingBreak = out.state == GS_BREAK;
    showingFinal = isFreshFinal(out);
    if (out.state == GS_FINAL && !showingFinal) out.wentFinalMs = 0;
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
