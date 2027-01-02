#pragma once
#include "Config.h"
#include <algorithm>
#include <time.h>

// A late game can run past midnight. Use the same 5 a.m. local boundary as
// yesterday's scoreboard requests. Construct both ends in local time so a
// daylight-saving change doesn't move the cutoff by an hour.
struct ScoreboardDay {
  time_t checkedAt = 0, start = 0, end = 0;

  void update(time_t now) {
    if (now == checkedAt) return;
    checkedAt = now;
    start = end = 0;
    tm day = {};
    if (now <= MIN_VALID_EPOCH || !localtime_r(&now, &day)) return;
    if (day.tm_hour < 5) --day.tm_mday;
    day.tm_hour = 5;
    day.tm_min = day.tm_sec = 0;
    day.tm_isdst = -1;
    start = mktime(&day);
    ++day.tm_mday;
    day.tm_isdst = -1;
    end = mktime(&day);
  }

  bool contains(time_t event) const {
    return start > MIN_VALID_EPOCH && event >= start && event < end;
  }
};

// More results can pass through the league caches during a long break than
// fit on the board at once. Keep exact keys oldest first, without retaining
// the game payloads. Only the display advances this list.
struct RecapHistory {
  // Enough for fifteen minutes at the fastest (three-second) setting.
  static constexpr int CAPACITY = 300;
  static constexpr uint64_t SEEN = uint64_t(1) << 63;
  uint64_t entries[CAPACITY];
  int count = 0;

  // The feed validates decimal event IDs. Pack each digit and the colon
  // as a nonzero nibble, including leading zeroes and the league prefix.
  // One league digit, a colon and up to 13 digits occupy at most 60 bits.
  static uint64_t identity(const char* key) {
    static_assert(L_COUNT <= 10 && sizeof(GameInfo::eventId) <= 14, "packed scoreboard key");
    uint64_t value = 0;
    for (const char* p = key; *p; ++p) {
      if (*p >= '0' && *p <= ':') value = (value << 4) | uint64_t(*p - '0' + 1);
      else {
        // Non-ESPN labels (for example simulator fixtures) use a separate
        // namespace so they cannot alias a packed scoreboard ID.
        uint64_t hash = 14695981039346656037ULL;
        for (const char* s = key; *s; ++s) hash = (hash ^ uint8_t(*s)) * 1099511628211ULL;
        return (hash & ~SEEN) | (uint64_t(1) << 62);
      }
    }
    return value;
  }

  void clear() { count = 0; }

  void restartPass() {
    for (int i = 0; i < count; ++i) entries[i] &= ~SEEN;
  }

  // Zero sorts before the oldest result. A check-in resets only the pass
  // flag for the paused games, preserving recency across passes and polls.
  int order(const char* key) const {
    const uint64_t id = identity(key);
    for (int i = count - 1; i >= 0; --i)
      if ((entries[i] & ~SEEN) == id) return i + 1;
    return 0;
  }

  bool contains(const char* key) const {
    const int pos = order(key);
    return pos && (entries[pos - 1] & SEEN);
  }

  void erase(const char* key) {
    const int pos = order(key);
    if (pos) entries[pos - 1] &= ~SEEN;
  }

  void add(const char* key) {
    if (strEmpty(key)) return;
    const int pos = order(key);
    if (pos || count == CAPACITY) {
      const int remove = pos ? pos - 1 : 0;
      --count;
      if (remove < count)
        memmove(entries + remove, entries + remove + 1, (count - remove) * sizeof(entries[0]));
    }
    entries[count++] = identity(key) | SEEN;
  }
};

inline bool confirmedStoppage(const GameInfo& g) {
  return ENABLE_TIMEOUT_ROTATION && g.state == GS_LIVE &&
         supportsTimeoutRotation(g.league) && g.confirmedTimeout;
}

// An overnight tournament leaderboard belongs with the idle schedule.
inline bool inLiveSlate(const GameInfo& g) {
  return g.state == GS_LIVE || (g.state == GS_BREAK && g.league != L_PGA);
}

// Keep an evening in progress in the full-size daily cache across midnight.
// The smaller secondary cache can hold the new calendar day's early starts.
inline bool continuingEvening(const std::vector<GameInfo>& games, const ScoreboardDay& day,
                              const tm& localNow) {
  if (localNow.tm_hour >= 5) return false;
  for (const auto& g : games) {
    if (g.league == L_PGA || !inLiveSlate(g) || !day.contains(g.startEpoch)) continue;
    tm start = {};
    if (localtime_r(&g.startEpoch, &start) && start.tm_yday != localNow.tm_yday) return true;
  }
  return false;
}

inline bool usesDailyTeamBoard(int league) {
  return league != L_NFL && league != L_CFB && league != L_PGA;
}

// When no featured game is using the fast feed, watch the last game's
// restart without waiting for another multi-league sweep.
inline int loneIntermission(const std::vector<GameInfo>& games) {
  int index = -1;
  for (size_t i = 0; i < games.size(); ++i) {
    const auto& g = games[i];
    if (!inLiveSlate(g) || g.finalPending) continue;
    if (g.state != GS_BREAK || index >= 0) return -1;
    index = (int)i;
  }
  return index;
}

// At a three- or four-second dwell, the first eight scores can run out
// before a 25-second wait plus network time. Use the shortest normal sweep
// wait only when another batch is available and no one is playing.
inline bool fastRecapRefill(const std::vector<GameInfo>& games, int dwellSec,
                            const char* pin, bool moreResults) {
  if (!moreResults || dwellSec > 4 || !strEmpty(pin)) return false;
  bool paused = false;
  for (const auto& g : games) {
    if (g.state == GS_LIVE && !confirmedStoppage(g)) return false;
    if (g.state == GS_BREAK && g.league != L_PGA) paused = true;
  }
  return paused;
}

// tm_mon uses January = 0. The CFP is played in December and January.
inline bool earlyCfbBoard(const Settings& s, bool fastBoot, int month) {
  return fastBoot && s.leagueOn[L_CFB] && s.gamePriority.boost[L_CFB] && (month == 11 || month == 0);
}

inline bool higherPriority(const GameInfo& a, const GameInfo& b) {
  const bool aLive = a.state == GS_LIVE || a.state == GS_BREAK;
  const bool bLive = b.state == GS_LIVE || b.state == GS_BREAK;
  if (aLive != bLive) return aLive;
  if (a.isFavorite != b.isFavorite) return a.isFavorite;
  if (a.priority != b.priority) return a.priority > b.priority;
  return a.startEpoch < b.startEpoch;
}

// Old results must not fill a league cache or user game limit ahead of
// a pin, a live game or a score that still needs its delayed FINAL turn.
template <typename WasTracked>
inline int retentionRank(const GameInfo& g, const char* pin, const WasTracked& wasTracked) {
  if (!strEmpty(pin) && strEq(g.key, pin)) return 3;
  if (inLiveSlate(g)) return 2;
  if (g.state == GS_FINAL && (g.finalPending || wasTracked(g.key))) return 1;
  return 0;
}

// Fetch favorite leagues first on boot, preserving the user's order within
// each group. This must never change the ranking used to build the board.
inline int prioritizeFavoriteLeagues(uint8_t order[L_COUNT], const Settings& s) {
  bool favorite[L_COUNT] = {};
  for (const auto& team : s.favorites)
    if (team.league < L_COUNT && s.leagueOn[team.league]) favorite[team.league] = true;
  if (s.gamePriority.shareNfl && s.leagueOn[L_NFL]) favorite[L_NFL] = true;
  int next = 0;
  for (int i = 0; i < L_COUNT; ++i) {
    if (!favorite[order[i]]) continue;
    std::rotate(order + next, order + i, order + i + 1);
    ++next;
  }
  return next;
}

// Keep checking past the scheduled start until the feed confirms live play.
inline bool startDueForLivePoll(time_t start, time_t now) {
  return start > 0 && start <= now + 15 * 60;
}

// A long sweep can already be a minute old when published. Start the next
// sweep by half the live freshness window, with time for focus polls between
// sweeps even on a slow connection. A failed request never resets the age.
inline uint32_t liveSweepWait(const std::vector<GameInfo>& games, uint32_t now, uint32_t interval) {
  uint32_t oldest = 0;
  for (const auto& g : games) {
    if ((g.state != GS_LIVE && g.state != GS_BREAK) || !g.observedMs) continue;
    const uint32_t age = now - g.observedMs;
    if (age > oldest) oldest = age;
  }
  const uint32_t wait = oldest >= 60000UL ? 15000UL : 75000UL - oldest;
  return wait < interval ? wait : interval;
}

inline bool isFreshFinalWindow(const GameInfo& g, uint32_t nowMs, uint32_t windowMs = FRESH_FINAL_KEEP_MS) {
  return g.state == GS_FINAL && g.wentFinalMs != 0 &&
         (int32_t)(nowMs - g.wentFinalMs) >= 0 &&
         (nowMs - g.wentFinalMs) < windowMs;
}

// Minimum retained set even on a full live slate.
inline bool keepDuringLiveSlate(const GameInfo& g, uint32_t nowMs, const char* pinnedKey = nullptr) {
  if (g.state == GS_LIVE || g.state == GS_BREAK) return true;
  if (pinnedKey && pinnedKey[0] && strEq(g.key, pinnedKey)) return true;
  if (g.state == GS_FINAL && (g.finalPending || isFreshFinalWindow(g, nowMs))) return true;
  return false;
}

inline bool asciiEqNoCase(const char* a, const char* b) {
  if (!a || !b) return false;
  while (*a && *b) {
    unsigned char ca = (unsigned char)*a++;
    unsigned char cb = (unsigned char)*b++;
    if (ca >= 'a' && ca <= 'z') ca -= 32;
    if (cb >= 'a' && cb <= 'z') cb -= 32;
    if (ca != cb) return false;
  }
  return *a == *b;
}

// Linear national TV / major streaming broadcasts (excludes ESPN+, which carries
// thousands of low/mid-major college streams and must not bypass college filtering).
inline bool isNationalBroadcast(const char* b) {
  if (!b || !*b) return false;
  static const char* L[] = {"ABC", "CBS", "NBC", "FOX", "ESPN", "ESPN2", "FS1", "TNT", "TBS",
                            "TRUTV", "BTN", "PRIME", "PEACK", "NFLX", "NFLN", "CBSSN"};
  for (auto n : L)
    if (asciiEqNoCase(b, n)) return true;
  return false;
}
inline bool isNationalBroadcast(const String& b) { return isNationalBroadcast(b.c_str()); }

// Primary college slate: favorites, Power 4/5, Top 25, or linear national TV.
// Non-Power-4/5 games only backfill live queues when live coverage is thin.
inline bool isPrimaryCollegeGame(const GameInfo& g, bool nationalBroadcast) {
  if (!leagueInfo(g.league).college) return true;
  return g.isFavorite || g.isPowerConf || g.awayRank > 0 || g.homeRank > 0 || nationalBroadcast;
}

inline bool isPrimaryGame(const GameInfo& g) {
  return isPrimaryCollegeGame(g, isNationalBroadcast(g.broadcast));
}

// The rendering task can advance while a sweep is in flight. Freeze ranks
// before comparing games so the ordering can't change mid-sort. A null
// history leaves normal selection unchanged.
struct RecapSelection {
  const RecapHistory* history;
  const ScoreboardDay& day;
  const char* current;

  bool eligible(const GameInfo& g) const {
    return g.state == GS_FINAL && !g.finalPending && !g.syncing &&
           day.contains(g.startEpoch) && isPrimaryGame(g);
  }

  void rank(GameInfo& g) const {
    g.recapOrder = UINT16_MAX;
    if (!history || !eligible(g)) return;
    LockGuard lock;
    g.recapOrder = history->order(g.key);
  }

  // A result can borrow any free slot. The retention order lets a later
  // pin, live game or newly finished score reclaim it.
  size_t ordinaryLimit(const GameInfo& g, size_t normal, size_t hardLimit) const {
    return history && g.recapOrder != UINT16_MAX ? hardLimit : normal;
  }

  // Below pins, live games and fresh finals, keep the current result first.
  // Give favorites the first pass through new results. A favorite already
  // shown must still make space for the rest of a large league's scores.
  int priority(const GameInfo& g) const {
    if (!history) return 0;
    if (g.recapOrder == UINT16_MAX) return g.isFavorite ? 1 : 0;
    constexpr int unseen = RecapHistory::CAPACITY + 2;
    if (strEq(g.key, current)) return unseen + 2;
    if (!g.recapOrder) return unseen + (g.isFavorite ? 1 : 0);
    return unseen - g.recapOrder;
  }

  template <typename Reserved>
  int compare(const GameInfo& a, const GameInfo& b, const Reserved& reserved) const {
    const int ra = reserved(a), rb = reserved(b);
    if (ra != rb) return ra - rb;
    return !ra && history ? priority(a) - priority(b) : 0;
  }

  template <typename Reserved>
  bool prefer(const GameInfo& a, const GameInfo& b, const Reserved& reserved,
              const GamePriority& rules) const {
    const int cmp = compare(a, b, reserved);
    if (cmp) return cmp > 0;
    if (inLiveSlate(a) && inLiveSlate(b) && rules.rank(a) != rules.rank(b))
      return rules.rank(a) > rules.rank(b);
    return higherPriority(a, b);
  }

  // One league's schedules or previously seen results must not lock
  // another league out of the combined pool.
  template <typename Prefer>
  void replaceWeakest(std::vector<const GameInfo*>& candidates, const GameInfo& g,
                      const Prefer& preferred) const {
    auto weakest = std::max_element(candidates.begin(), candidates.end(),
        [&](const GameInfo* a, const GameInfo* b) { return preferred(*a, *b); });
    if (weakest != candidates.end() && preferred(g, **weakest)) *weakest = &g;
  }

  // The network task can spend several display turns gathering leagues.
  // Re-rank under the board lock just before sorting. If a different result
  // came on screen during that time and missed the cut, finish its turn
  // using the published score in place of the weakest unprotected result.
  template <typename Reserved>
  void prepareForPublish(std::vector<GameInfo>& incoming, const std::vector<GameInfo>& board,
                         const bool enabled[L_COUNT], const Reserved& reserved) const {
    if (!history) return;
    bool present = false;
    for (auto& g : incoming) {
      g.recapOrder = eligible(g) ? history->order(g.key) : UINT16_MAX;
      if (strEq(g.key, current)) present = true;
    }
    if (present || strEmpty(current)) return;
    for (const auto& prior : board) {
      if (!strEq(prior.key, current) || !enabled[prior.league] || !eligible(prior)) continue;
      GameInfo* weakest = nullptr;
      for (auto& g : incoming) {
        if (g.recapOrder == UINT16_MAX || reserved(g)) continue;
        if (!weakest || priority(g) < priority(*weakest)) weakest = &g;
      }
      if (weakest) {
        *weakest = prior;
        weakest->recapOrder = history->order(prior.key);
      }
      break;
    }
  }

  // Enforce the user's concurrent game limit after ranking the candidates.
  // Results left out here can come back from the cache on the next sweep.
  bool limitBoard(std::vector<GameInfo>& board, int maxGames) const {
    const int maxNonFav = constrain(maxGames, MIN_GAMES, MAX_NONFAV_GAMES);
    int nonFav = 0, fav = 0;
    bool more = false;
    board.erase(std::remove_if(board.begin(), board.end(), [&](const GameInfo& g) {
      if (g.isFavorite ? ++fav <= MAX_FAVORITE_GAMES : ++nonFav <= maxNonFav) return false;
      if (eligible(g)) more = true;
      return true;
    }), board.end());
    return more;
  }

  // An idle league normally reuses its response for 90 seconds. When it
  // has more results, refill at the next live sweep after a card was seen.
  bool needsRefill(const std::vector<GameInfo>& cache) const {
    if (!history) return false;
    LockGuard lock;
    bool ranked = false;
    for (const auto& g : cache) {
      if (g.recapOrder == UINT16_MAX) continue;
      ranked = true;
      if (history->order(g.key) > g.recapOrder) return true;
    }
    return !ranked;
  }
};

// Candidate filter for college leagues during feed collection.
// Non-Power-4/5 unranked non-national-TV college games are never stored as upcoming
// or old finals; when collegeScope == 1 they enter only while live/break (or fresh final).
inline bool keepCollegeCandidate(const GameInfo& g, uint8_t collegeScope, bool fav,
                                 bool pinned, bool wasLiveOrFresh) {
  if (!leagueInfo(g.league).college) return true;
  if (fav || pinned) return true;
  if (g.awayRank > 0 || g.homeRank > 0 || isNationalBroadcast(g.broadcast)) return true;
  if (collegeScope == 0) return false;
  if (g.isPowerConf) return true;
  return g.state == GS_LIVE || g.state == GS_BREAK || (g.state == GS_FINAL && wasLiveOrFresh);
}

// Keep the live-only optimization for a busy slate, but release it if the
// whole board is at intermission so the next sweep can refill the recap.
inline bool isFullLiveSlate(const std::vector<GameInfo>& games,
                            size_t minLiveFill = MIN_LIVE_FILL_GAMES) {
  size_t totalLive = 0;
  bool playing = false;
  for (const auto& g : games) {
    if (!inLiveSlate(g)) continue;
    if (g.state == GS_LIVE && !confirmedStoppage(g)) playing = true;
    if (++totalLive >= minLiveFill && playing) return true;
  }
  return false;
}

// Prunes an already-sorted candidate board:
// - Pads sparse live slates (< minLiveFill primary live) with top live mid-majors up to
//   minLiveFill total live games; drops unpinned mid-majors once primary live games fill it.
// - Busy slates drop schedules and old finals (keeping fresh/pending finals & pin).
// - Sparse or all-intermission slates retain the day's primary finals and
//   upcoming games. The display decides when to use them after broadcast sync.
// - When 0 primary games are live and < minLiveFill mid-majors are live: keeps live mid-majors
//   plus primary upcoming/final games.
// Returns true when secondary schedules can be released.
template <typename IsTodayFn>
inline bool applyLiveSlateFilter(std::vector<GameInfo>& kept, uint32_t nowMs,
                                 const char* pinnedKey, IsTodayFn isTodayStart,
                                 size_t minLiveFill = MIN_LIVE_FILL_GAMES) {
  const size_t primaryLive = std::count_if(kept.begin(), kept.end(), [](const GameInfo& g) {
    return inLiveSlate(g) && isPrimaryGame(g);
  });
  // Decide which mid-majors make the board before checking for active
  // play. An excluded game cannot take the remaining games out of recap.
  size_t totalLive = primaryLive;
  kept.erase(std::remove_if(kept.begin(), kept.end(), [&](const GameInfo& g) {
    if (!inLiveSlate(g) || isPrimaryGame(g)) return false;
    if (totalLive >= minLiveFill && (strEmpty(pinnedKey) || !strEq(g.key, pinnedKey))) return true;
    ++totalLive;
    return false;
  }), kept.end());
  const bool fullLive = isFullLiveSlate(kept, minLiveFill);
  const bool todayOnly = primaryLive > 0 || totalLive >= minLiveFill;
  kept.erase(std::remove_if(kept.begin(), kept.end(), [&](const GameInfo& g) {
    if (keepDuringLiveSlate(g, nowMs, pinnedKey)) return false;
    return fullLive || !isPrimaryGame(g) || (todayOnly && !isTodayStart(g.startEpoch));
  }), kept.end());
  return todayOnly;
}

inline bool applyLiveSlateFilter(std::vector<GameInfo>& kept, uint32_t nowMs,
                                 const char* pinnedKey = nullptr,
                                 size_t minLiveFill = MIN_LIVE_FILL_GAMES) {
  return applyLiveSlateFilter(kept, nowMs, pinnedKey, [](time_t) { return true; }, minLiveFill);
}

inline bool ordinaryGame(const GameInfo& g, const GamePriority& rules) {
  return !rules.featured(g) && g.state != GS_LIVE && g.state != GS_BREAK;
}

// The caller reserves limit slots before opening TLS. Replace the weakest
// eligible entry in place, even if every event in the feed is live.
template <typename Prefer = decltype(&higherPriority)>
inline void retainGame(std::vector<GameInfo>& games, const GameInfo& g,
                       size_t limit, size_t ordinaryLimit, const GamePriority& rules = GamePriority(),
                       Prefer prefer = higherPriority) {
  size_t ordinary = 0;
  GameInfo *weakest = nullptr, *weakestOrdinary = nullptr;
  for (auto& current : games) {
    if (strEq(current.key, g.key)) { current = g; return; }
    if (!weakest || prefer(*weakest, current)) weakest = &current;
    if (ordinaryGame(current, rules)) {
      ++ordinary;
      if (!weakestOrdinary || prefer(*weakestOrdinary, current)) weakestOrdinary = &current;
    }
  }
  if (ordinaryGame(g, rules) && ordinary >= ordinaryLimit) {
    weakest = weakestOrdinary;
  } else if (games.size() < limit) {
    games.push_back(g);
    return;
  }
  if (weakest && prefer(g, *weakest)) *weakest = g;
}
