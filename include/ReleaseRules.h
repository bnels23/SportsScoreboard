#pragma once
#include "Config.h"

enum class OtaRequest : uint8_t { None, Check, Install };
enum class OtaTrigger : uint8_t { CheckOnly, Manual, PowerOn, Background };

inline OtaTrigger otaTrigger(OtaRequest request, bool powerOn, bool alreadyChecked) {
  if (request == OtaRequest::Check) return OtaTrigger::CheckOnly;
  if (request == OtaRequest::Install) return OtaTrigger::Manual;
  return powerOn && !alreadyChecked ? OtaTrigger::PowerOn : OtaTrigger::Background;
}

inline bool requiresInstallChoice(OtaTrigger trigger, const char* offered, const char* latest) {
  return trigger == OtaTrigger::CheckOnly ||
         (trigger == OtaTrigger::Manual && (strEmpty(offered) || !strEq(offered, latest)));
}

inline bool deferForGame(OtaTrigger trigger, bool featuredLive) {
  return trigger == OtaTrigger::Background && featuredLive;
}

inline bool deadlineDue(uint32_t now, uint32_t deadline) {
  return (int32_t)(now - deadline) >= 0;
}

inline bool scoresExpired(uint32_t now, uint32_t last, bool live) {
  // Allow two expected refresh intervals, plus time for a multi-league sweep.
  return last && (int32_t)(now - last) > (live ? 150000 : 390000);
}

inline bool staleBoard(uint32_t now, uint32_t last, const std::vector<GameInfo>& games) {
  bool live = false;
  for (const auto& g : games) {
    if (g.state != GS_LIVE && g.state != GS_BREAK) continue;
    live = true;
    if (scoresExpired(now, g.observedMs, true)) return true;
  }
  return !games.empty() && scoresExpired(now, last, live);
}

inline bool watchdogExpired(uint32_t now, uint32_t heartbeat) {
  return heartbeat && (int32_t)(now - heartbeat) > 90000;
}

inline bool linkRecoveryDue(uint32_t now, uint32_t gateway, uint32_t transport, uint32_t attempt) {
  // Silent routers and remote-only failures must not kick a healthy LAN offline.
  return gateway && (int32_t)(now - gateway) > 42000 &&
         (!transport || (int32_t)(now - transport) > 42000) &&
         (!attempt || (int32_t)(now - attempt) > 120000);
}

inline bool hasEnabledLeague(const Settings& s) {
  for (bool enabled : s.leagueOn) if (enabled) return true;
  return false;
}

inline tm adjacentDay(tm local, int offset) {
  local.tm_mday += offset;
  local.tm_hour = 12;
  local.tm_min = local.tm_sec = 0;
  local.tm_isdst = -1;
  mktime(&local);
  return local;
}

inline bool shootout(int period, int seasonType, const char* detail) {
  return (detail && (strstr(detail, "/SO") || strstr(detail, "Shootout") ||
                     strEq(detail, "SO") || strstr(detail, "SHOOTOUT"))) ||
         (period >= 5 && seasonType != 3);
}

inline void prioritizePin(std::vector<int>& focus, const std::vector<GameInfo>& games, const char* pin) {
  if (pin && *pin) {
    for (size_t i = 0; i < focus.size(); ++i) {
      if (!strEq(games[focus[i]].key, pin)) continue;
      int id = focus[i];
      while (i) { focus[i] = focus[i-1]; --i; }
      focus[0] = id;
      break;
    }
  }
  if (focus.size() > MAX_FOCUS_GAMES) focus.resize(MAX_FOCUS_GAMES);
}

inline bool isStaleRegression(const GameInfo& cur, const GameInfo& cand) {
  if (cur.state == GS_FINAL && cand.state != GS_FINAL) return true;
  if ((cur.state == GS_LIVE || cur.state == GS_BREAK) && cand.state == GS_PRE) return true;
  if (cur.league == L_PGA)
    return cand.state != GS_FINAL && cand.period < cur.period;
  if ((cur.state == GS_LIVE || cur.state == GS_BREAK) && (cand.state == GS_LIVE || cand.state == GS_BREAK)) {
    if (cand.awayScore < cur.awayScore || cand.homeScore < cur.homeScore) return true;
    if (cur.league != L_MLB && cur.period > 0 && cand.period > 0) {
      if (cand.period < cur.period) return true;
      if (cand.period == cur.period) {
        if (cur.state == GS_BREAK && cand.state == GS_LIVE && !strEq(cur.statusText, "DELAY")) return true;
        if (cur.clockSec >= 0 && cand.clockSec >= 0 && cand.clockSec > cur.clockSec &&
            cand.awayScore == cur.awayScore && cand.homeScore == cur.homeScore)
          return true;
      }
    }
  }
  return false;
}

inline bool semverNewer(const char* a, const char* b) {
  int a1 = 0, a2 = 0, a3 = 0, b1 = 0, b2 = 0, b3 = 0;
  if (sscanf(a, "%d.%d.%d", &a1, &a2, &a3) != 3) return false;
  if (sscanf(b, "%d.%d.%d", &b1, &b2, &b3) != 3) return false;
  if (a1 != b1) return a1 > b1;
  if (a2 != b2) return a2 > b2;
  return a3 > b3;
}

// Do not count the same cached snapshot twice toward a score correction.
inline bool holdRegression(const GameInfo& old, const GameInfo& candidate) {
  if (!isStaleRegression(old, candidate)) return false;
  if (old.state == GS_FINAL || candidate.state == GS_PRE || candidate.period < old.period) return true;
  return !old.regressStrikes || (int32_t)(candidate.observedMs - old.observedMs) <= 0;
}

inline bool quarterOpeningClock(const GameInfo& g) {
  if (g.period < 2 || g.period > 4) return false;
  switch (g.league) {
    case L_NFL: case L_CFB: return g.clockSec == 900 || (g.clockSec < 0 && strEq(g.clockText, "15:00"));
    case L_NBA: return g.clockSec == 720 || (g.clockSec < 0 && strEq(g.clockText, "12:00"));
    case L_WNBA: case L_WCBB: return g.clockSec == 600 || (g.clockSec < 0 && strEq(g.clockText, "10:00"));
    default: return false;
  }
}

// ESPN may advance the period during the intermission without ever sending
// END_PERIOD. Only infer a break across adjacent quarters of this event.
// Use the incoming totals, including any late scoring play or correction.
inline void normalizeQuarterBreak(const GameInfo& old, GameInfo& g) {
  if (g.state != GS_LIVE || !quarterOpeningClock(g) || old.period + 1 != g.period ||
      (old.state != GS_LIVE && old.state != GS_BREAK) || old.syncing ||
      old.league != g.league || !strEq(old.key, g.key) || strEq(old.statusText, "DELAY")) return;
  g.state = GS_BREAK;
  g.period = old.period;
  g.clockSec = 0;
  copyStr(g.clockText, sizeof(g.clockText), "0:00");
  g.inTimeout = false;
  g.isHalftime = g.period == 2;
  copyStr(g.statusText, sizeof(g.statusText), g.isHalftime ? "HALF" : g.period == 1 ? "END Q1" : "END Q3");
}

// Recover period and clock when ESPN's football status lingers at a break (e.g. HALF)
// or 0:00 after situation.lastPlay.probability.secondsLeft has entered a later quarter.
inline bool resolveFootballPlayClock(LeagueId lg, int statusPeriod, bool isAtBreakEnd,
                                     int secondsLeft, int& outPeriod, int& outClockSec) {
  if ((lg != L_CFB && lg != L_NFL) || !isAtBreakEnd) return false;
  if (statusPeriod < 1 || statusPeriod >= 4) return false;
  const int boundarySec = (4 - statusPeriod) * 900;
  if (secondsLeft <= 0 || secondsLeft >= boundarySec) return false;
  outPeriod = 4 - (secondsLeft - 1) / 900;
  outClockSec = (secondsLeft - 1) % 900 + 1;
  return true;
}

// CFB marquee rule: postseason requires a CFP/Playoff/Championship game or Top-25 vs Top-25
// so single-ranked non-CFP bowls rotate normally even during a primetime window.
inline bool isMarqueeCfb(bool postseason, bool awayRanked, bool homeRanked,
                         bool national, bool primetimeWindow, bool cfpNote) {
  const bool top25Matchup = awayRanked && homeRanked;
  if (postseason) return cfpNote || top25Matchup;
  if (top25Matchup && national) return true;
  return (awayRanked || homeRanked) && national && primetimeWindow;
}
