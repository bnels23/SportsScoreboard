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
