#pragma once
#include "Config.h"
#include <algorithm>

inline bool higherPriority(const GameInfo& a, const GameInfo& b) {
  if (a.priority != b.priority) return a.priority > b.priority;
  return a.startEpoch < b.startEpoch;
}

// Keep checking past the scheduled start until the feed confirms live play.
inline bool startDueForLivePoll(time_t start, time_t now) {
  return start > 0 && start <= now + 15 * 60;
}

inline bool ordinaryGame(const GameInfo& g) {
  return !g.isFavorite && !g.isPrimetime && g.state != GS_LIVE && g.state != GS_BREAK;
}

// The caller reserves limit slots before opening TLS. Replace the weakest
// eligible entry in place, even if every event in the feed is live.
inline void retainGame(std::vector<GameInfo>& games, const GameInfo& g,
                       size_t limit, size_t ordinaryLimit) {
  size_t ordinary = 0;
  GameInfo *weakest = nullptr, *weakestOrdinary = nullptr;
  for (auto& current : games) {
    if (strEq(current.key, g.key)) { current = g; return; }
    if (!weakest || higherPriority(*weakest, current)) weakest = &current;
    if (ordinaryGame(current)) {
      ++ordinary;
      if (!weakestOrdinary || higherPriority(*weakestOrdinary, current)) weakestOrdinary = &current;
    }
  }
  if (ordinaryGame(g) && ordinary >= ordinaryLimit) {
    weakest = weakestOrdinary;
  } else if (games.size() < limit) {
    games.push_back(g);
    return;
  }
  if (weakest && higherPriority(g, *weakest)) *weakest = g;
}
