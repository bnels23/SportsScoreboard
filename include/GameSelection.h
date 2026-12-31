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

// Primary college slate: favorites, Power 4/5, Top 25, or national TV.
// Non-Power-4/5 games can still fill remaining board space when collegeScope == 1.
inline bool isPrimaryCollegeGame(const GameInfo& g, bool nationalBroadcast) {
  if (!leagueInfo(g.league).college) return true;
  return g.isFavorite || g.isPowerConf || g.awayRank > 0 || g.homeRank > 0 || nationalBroadcast;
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
