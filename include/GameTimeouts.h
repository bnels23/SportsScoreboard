#pragma once
#include "BroadcastSync.h"
#include "ReleaseRules.h"

// Match complete ESPN play types. A generic official review or an ordinary
// hockey whistle is not evidence that play has gone to commercial.
inline TimeoutPlay timeoutPlayFor(LeagueId league, const char* type, const char* detail = nullptr, int down = 0) {
  char name[40];
  size_t n = 0;
  for (; type && *type; ++type) {
    unsigned char c = *type;
    if (isspace(c) || c == '-' || c == '(' || c == ')') continue;
    if (n == sizeof(name) - 1) return TimeoutPlay::Other;
    name[n++] = tolower(c);
  }
  name[n] = 0;
  if (!n) return TimeoutPlay::Missing;
  if (strEq(name, "fulltimeout") || strEq(name, "timeout") || strEq(name, "teamtimeout"))
    return TimeoutPlay::Full;
  if (strEq(name, "officialtvtimeout") || strEq(name, "tvtimeout") || strEq(name, "officialtimeout") ||
      strEq(name, "mediatimeout") || strEq(name, "commercialbreak") || strEq(name, "tvbreak") ||
      strEq(name, "commercialtimeout")) return TimeoutPlay::TV;
  if (league == L_NHL && strEq(name, "stoppage") && detail) {
    const auto reason = timeoutPlayFor(league, detail);
    return reason == TimeoutPlay::TV || reason == TimeoutPlay::Full ? reason : TimeoutPlay::Other;
  }
  if (league == L_MLB && strEq(name, "endinning")) return TimeoutPlay::TV;
  if (strEq(name, "endperiod") || strEq(name, "endofhalf") || strEq(name, "endhalf") ||
      strEq(name, "endofquarter") || strEq(name, "endquarter") || strEq(name, "endofgame") ||
      strEq(name, "endgame") || strEq(name, "endofregulation") || strEq(name, "endregulation") ||
      strEq(name, "endofovertime") || strEq(name, "endovertime") ||
      strEq(name, "cointoss") || strEq(name, "startofperiod") || strEq(name, "startperiod"))
    return TimeoutPlay::EndPeriod;
  if (league == L_NFL || league == L_CFB) {
    if (strEq(name, "twominutewarning") || strEq(name, "twominutetimeout") ||
        strEq(name, "scoringtimeout")) return TimeoutPlay::TV;
    if (strEq(name, "fieldgoalgood")) return TimeoutPlay::FieldGoal;
    if (strEq(name, "extrapointgood") || strEq(name, "twopointconversiongood") ||
        strEq(name, "twopointconversion") || strEq(name, "patgood")) return TimeoutPlay::Conversion;
    if (strEq(name, "extrapointmissed") || strEq(name, "extrapointblocked") ||
        strEq(name, "twopointconversionfailed")) return TimeoutPlay::FailedConversion;
    if (n >= 9 && strEq(name + n - 9, "touchdown")) return TimeoutPlay::Touchdown;
    if (strEq(name, "safety")) return TimeoutPlay::Safety;
    if (strEq(name, "punt") || strEq(name, "puntreturn") || strEq(name, "interception") ||
        strEq(name, "passinterceptionreturn") || strEq(name, "fumblerecoveryopponent") ||
        strEq(name, "turnoverondowns") || strEq(name, "fieldgoalmissed")) return TimeoutPlay::Turnover;
    if (strEq(name, "kickoff") || strEq(name, "kickoffreturn")) return TimeoutPlay::Kickoff;
    // A turnover on downs is often still typed as the preceding rush or pass.
    if (down == 1) return TimeoutPlay::FirstDown;
  }
  if (strEq(name, "shorttimeout") || strEq(name, "regulartimeout")) return TimeoutPlay::Team;
  if (strEq(name, "substitution")) return TimeoutPlay::Substitution;
  return TimeoutPlay::Other;
}

// Shared under the board lock. Track only the events we can keep polling
// while another score is displayed. The display reads the released bit only.
class GameTimeouts {
  static constexpr uint32_t gapMs = 15000, limitMs = 240000, footballLimitMs = 300000, graceMs = 4000;
  struct Slot {
    char key[sizeof(GameInfo::key)] = {};
    char highId[sizeof(GameInfo::lastPlayId)] = {};
    char clock[sizeof(GameInfo::clockText)] = {};
    int16_t period = 0, seconds = -1, away = 0, home = 0;
    uint32_t observed = 0, fastAt = 0, start = 0, substitution = 0;
    bool seen = false, haveFast = false, pending = false, active = false, grace = false;
    char previousBreak[sizeof(GameInfo::lastPlayId)] = {};
    uint8_t possession = 0, points = 0;
    uint32_t pointsAt = 0;
    TimeoutPlay lastType = TimeoutPlay::Missing;
    bool isFootball = false;

    // Basketball uses increasing decimal play IDs. Compare as strings to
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

    // Football IDs can decrease after a timeout and PATs can use negative
    // temporary IDs. Remember the last two breaks instead of sorting them.
    void football(const GameInfo& g, bool continuous, bool live, bool label, bool same, bool covered) {
      const char* id = g.lastPlayId;
      const char* digits = *id == '-' ? id + 1 : id;
      const bool valid = *digits && strspn(digits, "0123456789") == strlen(digits) && !strEq(digits, "0");
      const uint32_t at = g.observedMs;
      const bool samePeriod = period == g.period && continuous;
      const bool flipped = samePeriod && possession && g.possessionSide && possession != g.possessionSide;
      const auto kind = g.timeoutPlay;
      const bool change = kind == TimeoutPlay::Turnover || kind == TimeoutPlay::FirstDown;
      // The score and play description can arrive in either order. Preserve
      // the six-point touchdown until the conversion has actually resolved.
      if (!samePeriod || !same || at - pointsAt > 12000) points = 0;
      if (samePeriod && g.homeScore >= home && g.awayScore >= away) {
        const int gain = g.homeScore - home + g.awayScore - away;
        if (gain > 0 && gain <= 8) { points = gain; pointsAt = at; }
      }
      const bool scored = (kind == TimeoutPlay::FieldGoal && points == 3) ||
          (kind == TimeoutPlay::Safety && points == 2) ||
          ((kind == TimeoutPlay::Touchdown || kind == TimeoutPlay::Conversion) &&
           (points == 1 || points == 2 || points == 7 || points == 8)) ||
          kind == TimeoutPlay::FailedConversion;
      const bool current = strEq(highId, id);
      const bool repeat = current && kind == lastType;
      const bool wasPending = pending;
      pending = false;
      if (!live || !valid || !covered) active = false;
      else if (active) {
        // A new kickoff or snap ends the commercial even at the same clock.
        active = same && (label || (repeat && !(change && flipped)));
        if (active && label && !current) rememberFootball(id);
      } else if (wasPending && repeat && same && at - start <= 10000) {
        if (label) active = at - start <= 6000;
        else if (change && !flipped && possession && g.possessionSide == possession) {
          // Allow a quick snap to cancel an inferred possession break.
          active = at - start >= 6000;
          pending = !active;
        }
      } else if (!current && !strEq(previousBreak, id) &&
                 (label || (samePeriod && (scored || (change && flipped))))) {
        rememberFootball(id);
        start = at;
        pending = !continuous || change;
        active = !pending;
      }
      lastType = kind;
      // ESPN sometimes omits possession on the punt itself and fills it
      // in on the next observation. Never carry it across a score or kickoff.
      if (g.possessionSide || !samePeriod || kind != TimeoutPlay::Turnover) possession = g.possessionSide;
      period = g.period;
      seconds = g.clockSec;
      copyStr(clock, sizeof(clock), g.clockText);
      away = g.awayScore;
      home = g.homeScore;
    }

    void rememberFootball(const char* id) {
      copyStr(previousBreak, sizeof(previousBreak), highId);
      copyStr(highId, sizeof(highId), id);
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
      const bool live = g.state == GS_LIVE && g.period > 0 &&
                        (g.league == L_MLB || g.clockSec >= 0 || *g.clockText);
      const bool label = g.timeoutPlay == TimeoutPlay::Full || g.timeoutPlay == TimeoutPlay::TV ||
                         g.timeoutPlay == TimeoutPlay::Team;
      const bool same = g.period == period && g.awayScore == away && g.homeScore == home &&
                        g.clockSec == seconds && strEq(clock, g.clockText);
      if (g.league == L_NFL || g.league == L_CFB) {
        football(g, continuous, live, label, same, haveFast && now - fastAt < gapMs);
        return;
      }
      const bool newer = advance(g.lastPlayId);
      if (active) {
        // A TV upgrade at the same clock belongs to the same break. Consume
        // its ID without moving either the hard cap or the substitution timer.
        if (!live || !same || g.timeoutPlay == TimeoutPlay::Other ||
            g.timeoutPlay == TimeoutPlay::EndPeriod ||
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
      uint32_t deadline = s.start + (s.isFootball ? footballLimitMs : limitMs);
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
        s.isFootball = g.league == L_NFL || g.league == L_CFB;
        // Don't re-open an old label after losing and regaining a slot.
        for (const auto& old : board) {
          if (!strEq(old.key, g.key) || !old.lastFastPollMs) continue;
          if (s.isFootball) s.rememberFootball(old.lastPlayId);
          else s.advance(old.lastPlayId);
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
static_assert(sizeof(GameTimeouts) <= 448, "focus timeout RAM budget");
