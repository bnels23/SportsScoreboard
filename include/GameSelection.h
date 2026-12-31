#pragma once
#include "Config.h"
#include <algorithm>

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

// During live play, store only active/break games, fresh/pending finals (so they
// stay visible and flash FINAL), and any manually pinned game.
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

// True when enough live games are underway (>= minLiveFill) to fill the board
// without keeping today's upcoming primary games for timeout/halftime break coverage.
inline bool isFullLiveSlate(const std::vector<GameInfo>& games,
                            size_t minLiveFill = MIN_LIVE_FILL_GAMES) {
  size_t totalLive = 0;
  for (const auto& g : games) {
    if (g.state != GS_LIVE && g.state != GS_BREAK) continue;
    if (++totalLive >= minLiveFill) return true;
  }
  return false;
}

// Prunes an already-sorted candidate board:
// - Pads sparse live slates (< minLiveFill primary live) with top live mid-majors up to
//   minLiveFill total live games; drops unpinned mid-majors once primary live games fill it.
// - When total live >= minLiveFill: drops all upcoming games & old finals (keeps fresh/pending finals & pin).
// - When 1..(minLiveFill-1) live games include a primary game: keeps today's primary upcoming games
//   (for focus timeout/halftime break cycling & Games tab) while dropping old finals and future-day schedules.
// - When 0 primary games are live and < minLiveFill mid-majors are live: keeps live mid-majors
//   plus primary upcoming/final games.
// Returns true when secondary yesterday/tomorrow caches should be cleared (any primary live or >= minLiveFill live).
template <typename IsTodayFn>
inline bool applyLiveSlateFilter(std::vector<GameInfo>& kept, uint32_t nowMs,
                                 const char* pinnedKey, IsTodayFn isTodayStart,
                                 size_t minLiveFill = MIN_LIVE_FILL_GAMES) {
  size_t primaryLive = 0, midLive = 0;
  for (const auto& g : kept) {
    if (g.state != GS_LIVE && g.state != GS_BREAK) continue;
    if (isPrimaryGame(g)) ++primaryLive;
    else ++midLive;
  }
  const size_t totalLive = primaryLive + midLive;
  const bool fullLive = totalLive >= minLiveFill;
  const size_t allowedMidLive = (primaryLive >= minLiveFill) ? 0 : (minLiveFill - primaryLive);
  size_t keptMidLive = 0;
  size_t write = 0;
  for (size_t i = 0; i < kept.size(); ++i) {
    const auto& g = kept[i];
    const bool pinned = pinnedKey && pinnedKey[0] && strEq(g.key, pinnedKey);
    const bool live = g.state == GS_LIVE || g.state == GS_BREAK;
    const bool primary = isPrimaryGame(g);
    bool keep = false;
    if (pinned) {
      keep = true;
      if (live && !primary) ++keptMidLive;
    } else if (live) {
      if (primary) {
        keep = true;
      } else if (keptMidLive < allowedMidLive) {
        keep = true;
        ++keptMidLive;
      }
    } else if (fullLive) {
      keep = keepDuringLiveSlate(g, nowMs, pinnedKey);
    } else if (primaryLive > 0) {
      keep = keepDuringLiveSlate(g, nowMs, pinnedKey) ||
             (g.state == GS_PRE && primary && isTodayStart(g.startEpoch));
    } else {
      keep = primary || keepDuringLiveSlate(g, nowMs, pinnedKey);
    }
    if (keep) {
      if (write != i) kept[write] = g;
      ++write;
    }
  }
  kept.resize(write);
  return fullLive || primaryLive > 0;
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
inline void retainGame(std::vector<GameInfo>& games, const GameInfo& g,
                       size_t limit, size_t ordinaryLimit, const GamePriority& rules = GamePriority()) {
  size_t ordinary = 0;
  GameInfo *weakest = nullptr, *weakestOrdinary = nullptr;
  for (auto& current : games) {
    if (strEq(current.key, g.key)) { current = g; return; }
    if (!weakest || higherPriority(*weakest, current)) weakest = &current;
    if (ordinaryGame(current, rules)) {
      ++ordinary;
      if (!weakestOrdinary || higherPriority(*weakestOrdinary, current)) weakestOrdinary = &current;
    }
  }
  if (ordinaryGame(g, rules) && ordinary >= ordinaryLimit) {
    weakest = weakestOrdinary;
  } else if (games.size() < limit) {
    games.push_back(g);
    return;
  }
  if (weakest && higherPriority(g, *weakest)) *weakest = g;
}
