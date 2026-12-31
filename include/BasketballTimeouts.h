#pragma once
#include "BroadcastSync.h"
#include "ReleaseRules.h"

// Only structured lastPlay.type.text from the two measured feeds is evidence.
inline TimeoutPlay basketballPlay(const char* type) {
  char name[20];
  size_t n = 0;
  for (; type && *type; ++type) {
    unsigned char c = *type;
    if (isspace(c)) continue;
    if (n == sizeof(name) - 1) return TimeoutPlay::Other;
    name[n++] = tolower(c);
  }
  name[n] = 0;
  if (!n) return TimeoutPlay::Missing;
  if (strEq(name, "fulltimeout")) return TimeoutPlay::Full;
  if (strEq(name, "officialtvtimeout")) return TimeoutPlay::TV;
  if (strEq(name, "shorttimeout") || strEq(name, "regulartimeout")) return TimeoutPlay::Team;
  if (strEq(name, "substitution")) return TimeoutPlay::Substitution;
  return TimeoutPlay::Other;
}

// Shared under the board lock. Track only the events we can keep polling
// while another score is displayed. The display reads the released bit only.
class BasketballTimeouts {
  static constexpr uint32_t gapMs = 15000, limitMs = 240000, graceMs = 4000;
  struct Slot {
    char key[sizeof(GameInfo::key)] = {};
    char highId[sizeof(GameInfo::lastPlayId)] = {};
    char clock[sizeof(GameInfo::clockText)] = {};
    int16_t period = 0, seconds = -1, away = 0, home = 0;
    uint32_t observed = 0, fastAt = 0, start = 0, substitution = 0;
    bool seen = false, haveFast = false, pending = false, active = false, grace = false;

    // Both feeds issue increasing decimal play IDs. Compare as strings to
    // handle 18-digit college IDs and changes in digit count in the NBA.
    bool advance(const char* id) {
      if (!*id || *id == '0') return false;
      for (const char* p = id; *p; ++p)
        if (*p < '0' || *p > '9') return false;
      size_t n = strlen(id), prior = strlen(highId);
      if (n < prior || (n == prior && strcmp(id, highId) <= 0)) return false;
      copyStr(highId, sizeof(highId), id);
      return true;
    }

    void read(const GameInfo& g, bool fast, uint32_t now) {
      const uint32_t at = g.observedMs;
      if (g.regressStrikes || (seen && (int32_t)(at - observed) <= 0) ||
          (int32_t)(now - at) < 0) return;
      const bool continuous = haveFast && at - fastAt < gapMs;
      seen = true;
      observed = at;
      if (fast) {
        haveFast = true;
        fastAt = at;
      }
      const bool newer = advance(g.lastPlayId);
      const bool live = g.state == GS_LIVE && g.period > 0 && (g.clockSec >= 0 || *g.clockText);
      const bool label = g.timeoutPlay == TimeoutPlay::Full || g.timeoutPlay == TimeoutPlay::TV ||
                         g.timeoutPlay == TimeoutPlay::Team;
      const bool same = g.period == period && g.awayScore == away && g.homeScore == home &&
                        g.clockSec == seconds && strEq(clock, g.clockText);
      if (active) {
        // A TV upgrade at the same clock belongs to the same break. Consume
        // its ID without moving either the hard cap or the substitution timer.
        if (!live || !same || g.timeoutPlay == TimeoutPlay::Other ||
            (g.timeoutPlay == TimeoutPlay::Missing && newer)) active = false;
        else if (g.timeoutPlay == TimeoutPlay::Substitution && !grace) {
          grace = true;
          substitution = at;
        }
        return;
      }
      const bool confirm = pending && period == g.period && at - start <= 6000 &&
                           ((!newer && strEq(highId, g.lastPlayId)) ||
                            (newer && same && g.timeoutPlay == TimeoutPlay::TV));
      pending = false;
      if (!live || !label || (!newer && !confirm) || now - at >= gapMs) return;

      // A team call can lead the clock or the last free throw by one poll.
      // Also require confirmation on joining a game or recovering coverage.
      if (!confirm) start = at;
      pending = !confirm && (!continuous || g.timeoutPlay == TimeoutPlay::Team);
      active = !pending && haveFast && now - fastAt < gapMs;
      grace = false;
      period = g.period;
      seconds = g.clockSec;
      copyStr(clock, sizeof(clock), g.clockText);
      away = g.awayScore;
      home = g.homeScore;
    }
  };
  Slot slots[MAX_FOCUS_GAMES];

  Slot* find(const char* key) {
    for (auto& s : slots) if (*s.key && strEq(s.key, key)) return &s;
    return nullptr;
  }

  static void end(Slot& s, std::vector<GameInfo>& board, BroadcastBuffer& buffer,
                  uint32_t at, bool lost) {
    s.active = false;
    logf("timeout %s end %s at %lu", s.key, lost ? "coverage" : "timer", (unsigned long)at);
    for (size_t i = 0; i < board.size(); ++i) {
      if (!strEq(s.key, board[i].key)) continue;
      buffer.endTimeout(board[i], i, at, lost);
      break;
    }
  }

 public:
  // Called even between polls, including when the network is unavailable.
  void expire(std::vector<GameInfo>& board, BroadcastBuffer& buffer, uint32_t now) {
    for (auto& s : slots) {
      if (!s.active) continue;
      uint32_t deadline = s.start + limitMs;
      if (s.grace && deadlineDue(deadline, s.substitution + graceMs)) deadline = s.substitution + graceMs;
      if (deadlineDue(now, s.fastAt + gapMs)) end(s, board, buffer, now, true);
      else if (deadlineDue(now, deadline)) end(s, board, buffer, deadline, false);
    }
  }

  void select(const std::vector<GameInfo>& games, const std::vector<int>& focus,
              std::vector<GameInfo>& board, BroadcastBuffer& buffer, uint32_t now) {
    expire(board, buffer, now);
    for (auto& s : slots) {
      if (!*s.key) continue;
      bool keep = false;
      for (int i : focus) if (strEq(games[i].key, s.key)) keep = true;
      if (keep) continue;
      // A natural final/break is delivered on the broadcast timeline. Loss
      // of a live polling slot instead falls back to the last public score.
      if (s.active) {
        for (const auto& g : games)
          if (strEq(g.key, s.key) && g.state == GS_LIVE && !g.finalPending)
            end(s, board, buffer, now, true);
      }
      s = Slot{};
    }
    for (int i : focus) {
      const auto& g = games[i];
      if (!supportsTimeoutRotation(g.league) || find(g.key)) continue;
      for (auto& s : slots) {
        if (*s.key) continue;
        copyStr(s.key, sizeof(s.key), g.key);
        // Don't re-open an old label after losing and regaining a slot.
        for (const auto& old : board) {
          if (!strEq(old.key, g.key) || !old.lastFastPollMs) continue;
          s.advance(old.lastPlayId);
          s.seen = true;
          s.observed = old.observedMs;
          break;
        }
        break;
      }
    }
  }

  void observe(GameInfo& g, bool fast, uint32_t now) {
    if (!supportsTimeoutRotation(g.league)) return;
    Slot* s = find(g.key);
    if (s) {
      const bool before = s->active;
      s->read(g, fast, now);
      if (s->active != before)
        logf("timeout %s %s play %s at %lu", g.key, s->active ? "start" : "end", g.lastPlayId,
             (unsigned long)g.observedMs);
    }
    g.confirmedTimeout = s && s->active;
  }
};
static_assert(sizeof(BasketballTimeouts) <= 352, "focus timeout RAM budget");
