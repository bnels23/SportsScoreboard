#include <cassert>
#include <cstdio>
#define ENABLE_SERIAL_STREAM 0
#include "BroadcastSync.h"
#include "GameTimeouts.h"
#include "BroadcastJson.h"
#include "PriorityJson.h"
#include "DisplayRenderer.h"
#include "RotationEngine.h"
#include "ReleaseRules.h"

static GameInfo live(const char* key, LeagueId league = L_WCBB, const char* station = "ESPN+") {
  GameInfo g;
  copyStr(g.key, sizeof(g.key), key);
  copyStr(g.broadcast, sizeof(g.broadcast), station);
  copyStr(g.statusText, sizeof(g.statusText), "4Q 1:18");
  g.league = league;
  g.state = GS_LIVE;
  g.isFavorite = true;
  g.awayScore = 60;
  g.homeScore = 61;
  g.period = 4;
  g.clockSec = 78;
  g.possessionSide = 1;
  g.priority = 1200;
  return g;
}

static void gamePrioritySettings() {
  GamePriority rules;
  JsonDocument doc;
  auto apply = [&](const char* json) {
    assert(!deserializeJson(doc, json));
    return readGamePriority(doc.as<JsonVariantConst>()["gamePriority"], rules);
  };
  assert(apply("{}") && !rules.shareNfl);
  for (bool enabled : rules.boost) assert(enabled);
  assert(apply(R"({"gamePriority":{"boost":{"wcbb":false}}})"));
  assert(apply(R"({"gamePriority":{"shareNfl":true}})"));
  assert(rules.shareNfl && rules.boost[L_CBB] && !rules.boost[L_WCBB]);
  assert(!apply(R"({"gamePriority":{"shareNfl":false,"boost":{"nba":0}}})"));
  assert(!apply(R"({"gamePriority":{"boost":{"bogus":true}}})"));
  assert(!apply(R"({"gamePriority":{"shareNfl":"true"}})"));
  assert(!apply(R"({"gamePriority":null})"));
  assert(rules.shareNfl && rules.boost[L_NBA]);
  doc.clear();
  writeGamePriority(doc.to<JsonObject>(), rules);
  GamePriority restored;
  assert(readGamePriority(doc.as<JsonVariantConst>(), restored) && !(rules != restored));
}

static void standardDelay() {
  const auto defaults = defaultSettings().broadcastSync;
  assert(defaults.mode == SyncMode::Custom && defaults.seconds == 20);
  for (int league = 0; league < L_COUNT; ++league)
    for (const char* station : {"", "ESPN", "ESPN+", "FOX"})
      assert(defaults.delayFor(live("1:1", (LeagueId)league, station)) == 20);

  JsonDocument doc;
  auto stored = [&]() {
    BroadcastSettings s;
    JsonVariantConst sync = doc["broadcastSync"];
    if (!sync.isUnbound()) assert(readBroadcastSync(sync, s));
    upgradeBroadcastPreset(sync, s);
    return s;
  };
  assert(stored().seconds == 20);
  assert(!deserializeJson(doc, R"({"broadcastSync":{"mode":"auto","seconds":15,"rules":[["ESPN+","wcbb",15],["ESPN+","cbb",15],["ESPN+","*",10]]}})"));
  JsonObject sync = doc["broadcastSync"];
  assert(stored().mode == SyncMode::Custom && stored().seconds == 20);
  sync["mode"] = "custom";
  assert(stored().seconds == 20);
  sync["mode"] = "off";
  assert(stored().mode == SyncMode::Off && stored().seconds == 15);
  sync["mode"] = "custom";
  sync["seconds"] = 25;
  assert(stored().seconds == 25);
  sync["seconds"] = 15;
  sync["rules"][0][2] = 16;
  assert(stored().seconds == 15 && stored().rules[0].seconds == 16);
  sync["mode"] = "auto";
  assert(stored().mode == SyncMode::Automatic);
  sync["rules"][0][2] = 15;
  sync["v"] = 2;
  assert(stored().mode == SyncMode::Automatic);
  sync["mode"] = "custom";
  assert(stored().seconds == 15);

  BroadcastBuffer buffer;
  std::vector<GameInfo> board, feed{live("1:1", L_CFB, "")};
  feed[0].observedMs = 1000;
  buffer.publish(board, feed, defaults, 5000);
  buffer.release(board, 20999);
  assert(board[0].syncing && !board[0].homeScore && !board[0].possessionSide);
  buffer.release(board, 21000);
  assert(!board[0].syncing && board[0].homeScore == 61 && !board[0].lastScoreChangeMs);
  auto update = feed[0];
  update.observedMs = 22000;
  update.homeScore += 3;
  update.possessionSide = 2;
  buffer.focus(board, 0, update, defaults, 22000);
  update.observedMs = 23000;
  update.state = GS_FINAL;
  buffer.focus(board, 0, update, defaults, 23000);
  buffer.release(board, 41999);
  assert(board[0].homeScore == 61 && board[0].possessionSide == 1 && !board[0].lastScoreChangeMs);
  buffer.release(board, 42000);
  assert(board[0].homeScore == 64 && board[0].possessionSide == 2 && board[0].lastScoreChangeMs == 42000);
  buffer.release(board, 42999);
  assert(board[0].state == GS_LIVE);
  buffer.release(board, 43000);
  assert(board[0].state == GS_FINAL);
}

static void settings() {
  BroadcastSettings s;
  s.mode = SyncMode::Automatic;
  assert(s.delayFor(live("3:1")) == 15);
  assert(s.delayFor(live("2:1", L_CBB)) == 15);
  assert(s.delayFor(live("1:1", L_CFB)) == 10);
  assert(s.delayFor(live("1:1", L_CFB, "ESPN")) == 0);
  assert(s.delayFor(live("3:1", L_WCBB, "")) == 0);
  JsonDocument doc;
  auto read = [&](const char* json) {
    assert(!deserializeJson(doc, json));
    return readBroadcastSync(doc.as<JsonVariantConst>(), s);
  };
  assert(read(R"({"mode":"auto","seconds":60,"rules":[["*","*",2],["FOX","*",8],["*","cfb",7],["FOX","cfb",0]]})"));
  assert(s.delayFor(live("1:1", L_CFB, "FOX")) == 0);
  assert(s.delayFor(live("1:1", L_CFB, "")) == 7);
  assert(s.delayFor(live("3:1", L_WCBB, "FOX")) == 8);
  assert(s.delayFor(live("3:1")) == 2);
  assert(!read(R"({"mode":"maybe","seconds":15,"rules":[]})"));
  assert(!read(R"({"mode":"auto","seconds":-1,"rules":[]})"));
  assert(!read(R"({"mode":"off","seconds":61,"rules":[]})"));
  assert(!read(R"({"mode":"auto","seconds":10,"rules":[["FOX","cfb",4],["FOX","cfb",5]]})"));
  assert(!read(R"({"mode":"auto","seconds":10,"rules":[["FOX","cfb",2.5]]})"));
  assert(!read(R"({"mode":"auto","seconds":10,"rules":[["TOOLONG","cfb",10]]})"));
  assert(!read(R"({"mode":"auto","seconds":10,"rules":[["ESPN","oops",10]]})"));
  assert(!read(R"({"mode":"auto","seconds":10,"rules":[["ESPN","cfb",61]]})"));
  assert(s.count == 4 && s.seconds == 60 && s.delayFor(live("3:1")) == 2);
  JsonDocument exportDoc;
  writeBroadcastSync(exportDoc.to<JsonObject>(), s);
  std::string json;
  serializeJson(exportDoc, json);
  assert(read(json.c_str()) && s.count == 4 && s.delayFor(live("1:1", L_CFB, "FOX")) == 0);
  for (int i = 0; i < MAX_SYNC_RULES; ++i) {
    SyncRule& rule = s.rules[i];
    snprintf(rule.station, sizeof(rule.station), "ABC%03d", i);
    rule.league = L_WCBB;
    rule.seconds = 60;
  }
  s.count = MAX_SYNC_RULES;
  writeBroadcastSync(exportDoc.to<JsonObject>(), s);
  assert(measureJson(exportDoc) < 500 && readBroadcastSync(exportDoc.as<JsonVariantConst>(), s));
  exportDoc["rules"].add<JsonArray>();
  assert(!readBroadcastSync(exportDoc.as<JsonVariantConst>(), s));
  assert(read(R"({"mode":"auto","seconds":0,"rules":[]})") && s.delayFor(live("3:1")) == 0);
}

static void timing() {
  BroadcastSettings s;
  s.mode = SyncMode::Automatic;
  BroadcastBuffer buffer;
  std::vector<GameInfo> board, feed = {live("3:1"), live("1:2", L_CFB, "ESPN")};
  feed[0].observedMs = 1000;
  buffer.publish(board, feed, s, 3000);
  assert(board[0].syncing && board[0].homeScore == 0 && board[0].possessionSide == 0);
  assert(strEq(board[0].statusText, "SYNCING") && board[0].syncDelaySec == 15);
  assert(feed[0].homeScore == 61 && !feed[0].syncing);
  assert(board[1].homeScore == 61 && !board[1].syncing && !board[1].syncDelaySec);
  GameInfo next = feed[0];
  next.awayScore = 63;
  next.possessionSide = 2;
  next.clockSec = 70;
  next.isCrunchTime = next.isUpsetAlert = true;
  next.priority = 1780;
  next.observedMs = 5000;
  strcpy(next.statusText, "4Q 1:10");
  buffer.focus(board, 0, next, s, 5000);
  next.observedMs = 8000;  // Repeated polls never extend the hold.
  buffer.focus(board, 0, next, s, 8000);
  assert(buffer.latest(board[0], 0).awayScore == 63 && board[0].observedMs == 8000);
  next.homeScore = 64;
  next.observedMs = 11000;
  next.broadcast[0] = 0;
  buffer.focus(board, 0, next, s, 11000);
  assert(board[0].syncDelaySec == 15 && strEq(board[0].broadcast, "ESPN+"));
  assert(buffer.latest(board[0], 0).homeScore == 64);
  buffer.release(board, 15999);
  assert(board[0].syncing);
  buffer.release(board, 16000);
  assert(!board[0].syncing && board[0].awayScore == 60 && board[0].homeScore == 61);
  assert(!board[0].lastScoreChangeMs && board[0].clockSec == 78);
  assert(!board[0].isCrunchTime && board[0].possessionSide == 1 && board[0].priority == 1200);
  feed = {board[1], buffer.latest(board[0], 0)};
  buffer.publish(board, feed, s, 19500);
  assert(strEq(board[1].key, "3:1") && board[1].homeScore == 61 && feed[1].homeScore == 64);
  buffer.release(board, 19999);
  assert(board[1].awayScore == 60);
  buffer.release(board, 20000);
  assert(board[1].awayScore == 63 && board[1].homeScore == 61 && board[1].lastScoreChangeMs == 20000);
  assert(board[1].scoredSide == 1 && board[1].clockSec == 70 && strEq(board[1].statusText, "4Q 1:10"));
  assert(board[1].isCrunchTime && board[1].isUpsetAlert && board[1].possessionSide == 2 && board[1].priority == 1780);
  buffer.release(board, 26000);
  assert(board[1].homeScore == 64 && board[1].scoredSide == 2 && board[1].lastScoreChangeMs == 26000);

  next = buffer.latest(board[1], 1);
  next.state = GS_BREAK;
  next.observedMs = 27000;
  strcpy(next.statusText, "END 4Q");
  buffer.focus(board, 1, next, s, 27000);
  next.state = GS_FINAL;
  next.observedMs = 29000;
  strcpy(next.statusText, "FINAL");
  buffer.focus(board, 1, next, s, 29000);
  assert(board[1].state == GS_LIVE && !board[1].wentFinalMs && board[1].finalPending);
  assert(buffer.latest(board[1], 1).state == GS_FINAL);
  feed = {next};
  buffer.publish(board, feed, s, 31000);
  assert(board[0].state == GS_LIVE && feed[0].state == GS_FINAL);
  buffer.release(board, 42000);
  assert(board[0].state == GS_BREAK && board[0].finalPending && !board[0].wentFinalMs);
  buffer.release(board, 44000);
  assert(board[0].state == GS_FINAL && board[0].wentFinalMs == 44000 && !board[0].finalPending);
  buffer.publish(board, feed, s, 45000);
  assert(board[0].state == GS_FINAL);
}

static void changes() {
  BroadcastSettings s;
  s.mode = SyncMode::Custom;
  s.seconds = 60;
  BroadcastBuffer buffer;
  std::vector<GameInfo> board, feed = {live("3:1")};
  const uint32_t start = 0xfffff000u;
  buffer.publish(board, feed, s, start);
  buffer.release(board, start + 59999);
  assert(board[0].syncing);
  buffer.release(board, start + 60000);
  assert(!board[0].syncing && board[0].awayScore == 60);
  feed[0].awayScore = 62;
  buffer.focus(board, 0, feed[0], s, 70000);
  s.seconds = 8;
  buffer.configure(board, s, 78000);
  assert(board[0].awayScore == 62 && board[0].lastScoreChangeMs == 78000);
  feed[0].awayScore = 61;  // Downward correction, no new score flash.
  buffer.focus(board, 0, feed[0], s, 79000);
  s.seconds = 20;
  buffer.configure(board, s, 80300);
  buffer.release(board, 88000);
  assert(board[0].awayScore == 62);
  s.mode = SyncMode::Off;
  buffer.configure(board, s, 89000);
  assert(board[0].awayScore == 61 && board[0].lastScoreChangeMs == 78000);
  s.mode = SyncMode::Automatic;
  buffer.configure(board, s, 90000);
  assert(board[0].awayScore == 61 && !board[0].syncing);
  feed[0].awayScore = 64;
  buffer.focus(board, 0, feed[0], s, 91000);
  feed = {live("3:2")};
  buffer.publish(board, feed, s, 92000);
  buffer.release(board, 106000);
  assert(board[0].syncing && board[0].awayScore == 0);
  buffer.release(board, 107000);
  assert(board[0].awayScore == 60);
}

static void displayAndRotation() {
  BroadcastBuffer buffer;
  BroadcastSettings s;
  s.mode = SyncMode::Automatic;
  RotationEngine rotation;
  FrameBuffer fb;
  DisplayRenderer renderer(fb);
  std::vector<GameInfo> board, feed = {live("1:2", L_CFB, "ESPN"), live("3:1")};
  strcpy(feed[1].homeAbbr, "UNI");
  strcpy(feed[1].awayAbbr, "SIU");
  buffer.publish(board, feed, s, 1000);
  buffer.release(board, 16000);
  uint32_t elapsed;
  GameInfo visible;
  assert(rotation.current(board, 16000, 10000, visible, elapsed) && strEq(visible.key, "1:2"));
  renderer.drawGame(board[1], 16000, 0);
  uint8_t before[4096], after[4096];
  fb.toRgb565(before);
  feed[1].homeScore += 2;
  feed[1].possessionSide = 2;
  strcpy(feed[1].statusText, "4Q 1:10");
  buffer.focus(board, 1, feed[1], s, 17000);
  buffer.release(board, 31999);
  assert(rotation.current(board, 31999, 10000, visible, elapsed) && strEq(visible.key, "1:2"));
  renderer.drawGame(board[1], 31999, 0);
  fb.toRgb565(after);
  assert(memcmp(before, after, sizeof(before)) == 0);
  buffer.release(board, 32000);
  // The delayed score is available immediately without stealing the other
  // favorite's turn. Both games keep their full 30 seconds.
  assert(board[1].lastScoreChangeMs == 32000 && board[1].homeScore == 63);
  renderer.drawGame(board[1], 32000, 0);
  fb.toRgb565(after);
  assert(memcmp(before, after, sizeof(before)) != 0);
  assert(rotation.current(board, 32000, 10000, visible, elapsed) && strEq(visible.key, "1:2") && elapsed == 16000);
  assert(rotation.current(board, 45999, 10000, visible, elapsed) && strEq(visible.key, "1:2") && elapsed == 29999);
  assert(rotation.current(board, 46000, 10000, visible, elapsed) && strEq(visible.key, "3:1") && !elapsed);
  assert(visible.homeScore == 63 && visible.lastScoreChangeMs == 32000);
  assert(rotation.current(board, 75999, 10000, visible, elapsed) && strEq(visible.key, "3:1") && elapsed == 29999);
  assert(rotation.current(board, 76000, 10000, visible, elapsed) && strEq(visible.key, "1:2") && !elapsed);
}

static void timeoutEvidence() {
  assert(timeoutPlayFor(L_WCBB, "  Official TV\nTimeOut") == TimeoutPlay::TV);
  assert(timeoutPlayFor(L_WCBB, "full TIMEOUT") == TimeoutPlay::Full);
  assert(timeoutPlayFor(L_WCBB, "RegularTimeOut") == TimeoutPlay::Team);
  assert(timeoutPlayFor(L_WCBB, "ShortTimeOut") == TimeoutPlay::Team);
  assert(timeoutPlayFor(L_WCBB, "Official Review") == TimeoutPlay::Other);
  assert(timeoutPlayFor(L_WCBB, "Retains full timeout") == TimeoutPlay::Other);
  assert(timeoutPlayFor(L_WCBB, "") == TimeoutPlay::Missing);
  GameTimeouts tracker;
  BroadcastBuffer buffer;
  std::vector<GameInfo> board{live("3:1")};
  tracker.select(board, {0}, board, buffer, 0);
  auto& g = board[0];
  auto poll = [&](uint32_t at, const char* id, const char* type, bool fast = true) {
    g.observedMs = at;
    copyStr(g.lastPlayId, sizeof(g.lastPlayId), id);
    g.timeoutPlay = timeoutPlayFor(g.league, type);
    tracker.expire(board, buffer, at);
    tracker.observe(g, fast, at);
    return g.confirmedTimeout;
  };
  // Joined mid-break. Repeated cache entries, older samples and a held
  // regression cannot serve as confirmation.
  assert(!poll(1000, "90", "Full Timeout"));
  assert(!poll(1000, "90", "Full Timeout", false));
  assert(!poll(900, "91", "Full Timeout"));
  g.regressStrikes = 1;
  assert(!poll(2000, "90", "Full Timeout"));
  g.regressStrikes = 0;
  assert(poll(4000, "90", "Full Timeout"));
  g.clockSec--;
  assert(!poll(7000, "90", "Full Timeout"));
  assert(!poll(10000, "90", "Full Timeout"));
  assert(!poll(13000, "", "OfficialTVTimeOut"));
  assert(!poll(16000, "x", "Full Timeout"));
  assert(!poll(19000, "91", "Official Review"));
  // A long stopped clock and a foul are insufficient, even in double OT.
  g.inTimeout = true;
  g.period = 6;
  for (int i = 0; i < 60; ++i) assert(!poll(22000 + i*3000, "99", "PersonalFoul"));
  g.clockSec--;
  assert(poll(202000, "100", "Full Timeout"));
  ++g.homeScore;
  assert(!poll(205000, "100", "Full Timeout"));
  assert(!poll(208000, "100", "Full Timeout"));
  // College team label arrives before the clock and final free throw.
  assert(!poll(211000, "401922870123649931", "ShortTimeOut"));
  g.clockSec -= 6;
  ++g.awayScore;
  assert(poll(214000, "401922870123649931", "ShortTimeOut"));
  assert(poll(217000, "401922870123649932", "OfficialTVTimeOut"));
  assert(!poll(220000, "401922870123649933", "MadeFreeThrow"));
  assert(!poll(223000, "401922870123649931", "ShortTimeOut"));
  assert(!poll(226000, "401922870123649932", "OfficialTVTimeOut"));
  // New call after a free throw at the same clock. A TV upgrade can confirm it.
  assert(!poll(229000, "401922870123649934", "RegularTimeOut"));
  assert(poll(232000, "401922870123649935", "OfficialTVTimeOut"));
  assert(poll(235000, "401922870123649936", "Substitution"));
  assert(!poll(236000, "401922870123649937", "PersonalFoul"));
  assert(!poll(239000, "401922870123649938", "ShortTimeOut"));
  assert(!poll(245001, "401922870123649938", "ShortTimeOut"));
  assert(!poll(248000, "401922870123649938", "ShortTimeOut"));
  assert(poll(251000, "401922870123649939", "Full Timeout"));
  ++g.period;
  assert(!poll(254000, "401922870123649939", "Full Timeout"));
  assert(poll(257000, "401922870123649940", "Full Timeout"));
  g.state = GS_BREAK;
  assert(!poll(260000, "401922870123649940", "Full Timeout"));
  g.state = GS_LIVE;
  assert(!poll(280000, "401922870123649941", "Full Timeout"));
  assert(poll(283000, "401922870123649941", "Full Timeout"));
  g.state = GS_FINAL;
  assert(!poll(286000, "401922870123649941", "Full Timeout"));
}

static void teamBreaks() {
  assert(timeoutPlayFor(L_NHL, "Stoppage", "Icing") == TimeoutPlay::Other);
  assert(timeoutPlayFor(L_NHL, "Stoppage", "Goalie Stopped") == TimeoutPlay::Other);
  assert(timeoutPlayFor(L_NHL, "Stoppage", "TV Timeout") == TimeoutPlay::TV);
  assert(timeoutPlayFor(L_NFL, "Two-minute warning") == TimeoutPlay::TV);
  assert(timeoutPlayFor(L_CFB, "Official Timeout") == TimeoutPlay::TV);
  assert(timeoutPlayFor(L_NFL, "Fumble Recovery (Own)") == TimeoutPlay::Other);
  assert(timeoutPlayFor(L_CFB, "Fumble Recovery (Opponent)") == TimeoutPlay::Turnover);
  assert(timeoutPlayFor(L_CFB, "End Period", nullptr, 1) == TimeoutPlay::EndPeriod);
  assert(timeoutPlayFor(L_NFL, "End of Half", nullptr, 1) == TimeoutPlay::EndPeriod);
  assert(timeoutPlayFor(L_NFL, "End of Regulation", nullptr, 1) == TimeoutPlay::EndPeriod);
  assert(timeoutPlayFor(L_CFB, "Coin Toss", nullptr, 1) == TimeoutPlay::EndPeriod);
  assert(timeoutPlayFor(L_MLB, "End Inning") == TimeoutPlay::TV);
  assert(!supportsTimeoutRotation(L_PGA));
  for (auto league : {L_NFL,L_CFB,L_CBB,L_WCBB,L_WNBA,L_NBA,L_NHL,L_MLB}) {
    GameTimeouts tracker;
    BroadcastBuffer buffer;
    std::vector<GameInfo> board{live("focus", league)};
    tracker.select(board, {0}, board, buffer, 0);
    auto& g = board[0];
    if (league == L_MLB) g.clockSec = -1;
    auto poll = [&](uint32_t at, const char* id, const char* play) {
      g.observedMs = at;
      copyStr(g.lastPlayId, sizeof(g.lastPlayId), id);
      g.timeoutPlay = timeoutPlayFor(league, play);
      tracker.observe(g, true, at);
      return g.confirmedTimeout;
    };
    assert(!poll(1000, "100", "Other"));
    assert(poll(4000, "4018163520099990058", league == L_MLB ? "End Inning" : "Timeout"));
    assert(!poll(7000, "4018163520100000059", "Start"));
  }
}

static void footballBreaks(LeagueId league) {
  GameTimeouts tracker;
  BroadcastBuffer buffer;
  RotationEngine rotation;
  std::vector<GameInfo> board{live("football", league), live("other", L_NHL)};
  auto& g = board[0];
  g.homeScore = 21;
  g.awayScore = 18;
  g.isPrimetime = true;
  g.isFavorite = league == L_NFL; // Miami-Utah was the leading marquee, not a saved favorite.
  board[1].isFavorite = false;
  tracker.select(board, {0}, board, buffer, 0);
  GameInfo card;
  uint32_t elapsed, dwell;
  auto show = [&](uint32_t at, bool alternative) {
    board[1].observedMs = at;
    assert(rotation.current(board, at, 7000, card, elapsed, nullptr, false, &dwell));
    assert(strEq(card.key, alternative ? "other" : "football"));
    if (alternative) assert(dwell == 7000);
  };
  auto poll = [&](uint32_t at, const char* id, const char* type, int clock, int possession, int pts = 0, int down = 0) {
    tracker.expire(board, buffer, at);
    buffer.release(board, at);
    g.observedMs = at;
    g.clockSec = clock;
    g.possessionSide = possession;
    if (pts) { g.homeScore += pts; g.lastScoreChangeMs = at; }
    copyStr(g.lastPlayId, sizeof(g.lastPlayId), id);
    g.timeoutPlay = timeoutPlayFor(league, type, nullptr, down);
    tracker.observe(g, true, at);
    return g.confirmedTimeout;
  };
  assert(!poll(1000, "401874299655", "Timeout", 609, 2));
  assert(poll(5000, "401874299655", "Timeout", 609, 2));
  show(5000, true);
  assert(!poll(9000, "401874299655", "Timeout", 608, 2));
  show(9000, false);
  assert(!poll(13000, "401874299653", "Pass Incompletion", 604, 2));
  assert(poll(17000, "401874299659", "Timeout", 604, 2));
  assert(!poll(21000, "401874299659", "Timeout", 598, 2, 6));
  assert(!poll(25000, "401874299657", "Rushing Touchdown", 598, 0));
  assert(!poll(29000, "-90066480", "Extra Point Good", 598, 0));
  assert(poll(33000, "-90066480", "Extra Point Good", 598, 0, 1));
  show(35999, false);
  show(36000, true);
  for (uint32_t t = 37000; t < 297000; t += 4000)
    assert(poll(t, "-90066480", "Extra Point Good", 598, 0));
  assert(!poll(297000, "-90066480", "Extra Point Good", 597, 0));
  show(297000, false);
  assert(!poll(301000, "668", "Kickoff", 589, 1));
  assert(!poll(305000, "669", "Punt", 570, 0));
  assert(!poll(309000, "669", "Punt", 570, 2));
  assert(!poll(313000, "669", "Punt", 570, 2));
  assert(poll(317000, "669", "Punt", 570, 2));
  assert(!poll(321000, "670", "Rush", 570, 2));
  assert(!poll(325000, "671", "Interception", 567, 1));
  assert(!poll(329000, "672", "Pass Reception", 566, 1));
  assert(!poll(333000, "673", "Punt", 560, 1)); // possession unchanged
  assert(!poll(337000, "673", "Punt", 560, 1));
  assert(!poll(341000, "673", "Punt", 560, 1));
  assert(poll(345000, "674", "Field Goal Good", 550, 1, 3));
  assert(!poll(349000, "675", "Kickoff", 550, 2));
  assert(poll(353000, "676", "Passing Touchdown", 534, 2, 7));
  assert(!poll(357000, "677", "Kickoff", 534, 1));
  assert(!poll(361000, "678", "Pass Reception", 532, 2));
  assert(!poll(365000, "678", "Pass Reception", 532, 2));
  assert(!poll(369000, "692", "Pass Incompletion", 467, 2, 0, 4));
  assert(!poll(373000, "695", "Pass Incompletion", 465, 1, 0, 1));
  assert(!poll(377000, "695", "Pass Incompletion", 465, 1, 0, 1));
  assert(poll(381000, "695", "Pass Incompletion", 465, 1, 0, 1));
  assert(!poll(385000, "695", "Pass Incompletion", 463, 1, 0, 1));
}

static void timeoutLimits() {
  GameTimeouts tracker;
  BroadcastBuffer buffer;
  std::vector<GameInfo> board;
  for (auto key : {"6:0", "6:1", "6:2", "6:3", "6:4"}) board.push_back(live(key, L_NBA));
  std::vector<int> focus{0, 1, 2, 3, 4};
  prioritizePin(focus, board, "6:4");
  uint32_t base = UINT32_MAX - 11000;
  tracker.select(board, focus, board, buffer, base);
  for (auto& g : board) {
    g.observedMs = g.lastFastPollMs = base;
    tracker.observe(g, true, base);
    g.observedMs = g.lastFastPollMs = base + 3000;
    strcpy(g.lastPlayId, "19");
    g.timeoutPlay = TimeoutPlay::Full;
    tracker.observe(g, true, base + 3000);
    assert(g.confirmedTimeout == !strEq(g.key, "6:3"));
  }
  // A fifth game loses coverage. Re-entry with the same ID cannot reopen it.
  tracker.select(board, {0, 1, 2, 3}, board, buffer, base + 4000);
  assert(!board[4].confirmedTimeout);
  tracker.select(board, focus, board, buffer, base + 5000);
  for (int i = 1; i <= 2; ++i) {
    board[4].observedMs = base + 5000 + i * 3000;
    tracker.observe(board[4], true, board[4].observedMs);
    assert(!board[4].confirmedTimeout);
  }
  auto& g = board[0];
  g.observedMs = base + 12000;
  tracker.observe(g, false, g.observedMs);
  tracker.expire(board, buffer, base + 17999);
  assert(g.confirmedTimeout);
  tracker.expire(board, buffer, base + 18000);
  assert(!g.confirmedTimeout);
  g.observedMs = base + 19000;
  tracker.observe(g, true, g.observedMs);
  assert(!g.confirmedTimeout);
  // Repeated IDs, including a TV upgrade, cannot restart the four-minute cap.
  for (uint32_t t = 0; t < 240000; t += 4000) {
    g.observedMs = base + 22000 + t;
    strcpy(g.lastPlayId, t < 40000 ? "20" : "21");
    g.timeoutPlay = t < 40000 ? TimeoutPlay::Full : TimeoutPlay::TV;
    tracker.expire(board, buffer, g.observedMs);
    tracker.observe(g, true, g.observedMs);
    assert(g.confirmedTimeout);
  }
  tracker.expire(board, buffer, base + 262000);
  buffer.release(board, base + 262000);
  assert(!g.confirmedTimeout);
  g.observedMs = base + 263000;
  tracker.observe(g, true, g.observedMs);
  assert(!g.confirmedTimeout);
}

static void timeoutTimeline(uint32_t delayMs) {
  BroadcastSettings settings;
  settings.mode = SyncMode::Custom;
  settings.seconds = delayMs / 1000;
  GameTimeouts tracker;
  BroadcastBuffer buffer;
  RotationEngine rotation;
  std::vector<GameInfo> board{live("3:1"), live("0:2", L_NFL)};
  board[1].isFavorite = false;
  board[1].observedMs = 1000;
  tracker.select(board, {0}, board, buffer, 0);
  GameInfo raw = board[0], card;
  uint32_t elapsed;
  auto poll = [&](uint32_t now, const char* id, TimeoutPlay play) {
    raw.observedMs = raw.lastFastPollMs = now;
    raw.timeoutPlay = play;
    strcpy(raw.lastPlayId, id);
    tracker.expire(board, buffer, now);
    auto track = [&](GameInfo& sample) { tracker.observe(sample, true, now); };
    assert(buffer.refreshLive(board, {raw}, settings, now, track));
    assert(!buffer.refreshLive(board, {raw}, settings, now, [](GameInfo&) { assert(false); }));
  };
  auto show = [&](uint32_t now, const char* key) {
    tracker.expire(board, buffer, now);
    buffer.release(board, now);
    assert(rotation.current(board, now, 7000, card, elapsed) && strEq(card.key, key));
  };
  poll(1000, "10", TimeoutPlay::Other);
  ++raw.homeScore;
  raw.lastScoreChangeMs = 4000;
  poll(4000, "11", TimeoutPlay::TV);
  assert(buffer.latest(board[0], 0).confirmedTimeout);
  // Reordering and a cached sweep must preserve, but never confirm, evidence.
  std::vector<GameInfo> feed{board[1], raw};
  const size_t index = 1;
  tracker.select(feed, {1}, board, buffer, 4500);
  tracker.observe(feed[index], false, 4500);
  buffer.publish(board, feed, settings, 4500);
  if (delayMs) assert(!board[index].confirmedTimeout && board[index].homeScore == 61);
  for (uint32_t t = 7000; t < 4000 + delayMs; t += 3000) poll(t, "11", TimeoutPlay::TV);
  if (delayMs) show(3999 + delayMs, "3:1");
  show(4000 + delayMs, "3:1");
  assert(card.confirmedTimeout && card.homeScore == 62 && card.lastScoreChangeMs == 4000 + delayMs);
  show(6999 + delayMs, "3:1");
  show(7000 + delayMs, "0:2");
  uint32_t sub = 8000 + delayMs;
  poll(sub, "12", TimeoutPlay::Substitution);
  poll(sub + 3000, "13", TimeoutPlay::Substitution);
  show(sub + 3999, "0:2");
  tracker.expire(board, buffer, sub + 4000);
  assert(!buffer.latest(board[index], index).confirmedTimeout);
  if (delayMs) show(sub + 3999 + delayMs, "0:2");
  show(sub + 4000 + delayMs, "3:1");
  assert(!elapsed && !card.confirmedTimeout);
}

// A complete break can already be in the queue when the viewer sees its
// start. A pending final must not revoke coverage and reveal the end early.
static void queuedTimeoutReturn(bool final) {
  GameTimeouts tracker;
  BroadcastBuffer buffer;
  BroadcastSettings settings;
  settings.mode = SyncMode::Custom;
  settings.seconds = 15;
  RotationEngine rotation;
  std::vector<GameInfo> board{live("6:1", L_NBA), live("0:2", L_NFL)};
  board[1].isFavorite = false;
  board[0].observedMs = board[1].observedMs = 1000;
  tracker.select(board, {0}, board, buffer, 1000);
  GameInfo raw = board[0];
  tracker.observe(raw, true, 1000);
  auto poll = [&](uint32_t now) {
    raw.observedMs = now;
    assert(buffer.refreshLive(board, {raw}, settings, now,
        [&](GameInfo& sample) { tracker.observe(sample, true, now); }));
  };
  strcpy(raw.lastPlayId, "42");
  raw.timeoutPlay = TimeoutPlay::Full;
  poll(4000);
  raw.state = final ? GS_FINAL : GS_LIVE;
  --raw.clockSec;  // The old label persists through the restart.
  poll(8000);
  if (final) tracker.select(board, {}, board, buffer, 9000);
  assert(board[0].finalPending == final && !board[0].confirmedTimeout);
  assert(!buffer.latest(board[0], 0).confirmedTimeout);
  GameInfo card;
  uint32_t elapsed;
  auto show = [&](uint32_t now, const char* key) {
    tracker.expire(board, buffer, now);
    buffer.release(board, now);
    assert(rotation.current(board, now, 7000, card, elapsed) && strEq(card.key, key));
  };
  show(18999, "6:1");
  show(19000, "0:2");
  show(22999, "0:2");
  assert(board[0].confirmedTimeout && board[0].state == GS_LIVE);
  // When the delayed final releases, the favorite shows and flashes FINAL before returning to 0:2.
  show(23000, "6:1");
  assert(board[0].state == raw.state && !board[0].confirmedTimeout);
  if (final) {
    assert(card.state == GS_FINAL && !elapsed);
    show(37999, "6:1");
    show(38000, "0:2");
  } else {
    assert(!elapsed);
  }
}

static void timeoutCoverageLoss() {
  GameTimeouts tracker;
  BroadcastBuffer buffer;
  BroadcastSettings settings;
  settings.mode = SyncMode::Custom;
  settings.seconds = 60;
  std::vector<GameInfo> board{live("3:1")};
  tracker.select(board, {0}, board, buffer, 0);
  GameInfo raw = board[0];
  raw.observedMs = 1000;
  tracker.observe(raw, true, 1000);
  raw.observedMs = 4000;
  raw.timeoutPlay = TimeoutPlay::TV;
  strcpy(raw.lastPlayId, "20");
  ++raw.awayScore;
  tracker.observe(raw, true, 4000);
  buffer.focus(board, 0, raw, settings, 4000);
  assert(buffer.latest(board[0], 0).confirmedTimeout);
  tracker.expire(board, buffer, 19000);
  assert(!buffer.latest(board[0], 0).confirmedTimeout && board[0].awayScore == 60);
  buffer.release(board, 64000);
  assert(!board[0].confirmedTimeout && board[0].awayScore == 61);
}

static void quarterTransition(uint32_t delayMs) {
  BroadcastBuffer buffer;
  BroadcastSettings s;
  s.mode = delayMs ? SyncMode::Custom : SyncMode::Off;
  s.seconds = delayMs / 1000;
  RotationEngine rotation;
  GameInfo first = live("0:10", L_NFL, "NBC");
  first.period = 1;
  first.clockSec = 3;
  first.awayScore = 7;
  first.homeScore = 10;
  strcpy(first.statusText, "Q1 0:03");
  GameInfo other = live("0:20", L_NFL, "FOX");
  other.isFavorite = false;
  other.period = 1;
  std::vector<GameInfo> board, feed = {first, other};
  buffer.publish(board, feed, s, 1000);
  GameInfo out;
  uint32_t elapsed, dwell;
  auto display = [&](uint32_t t, bool next = false) {
    buffer.release(board, t);
    assert(rotation.current(board, t, 7000, out, elapsed, nullptr, next, &dwell));
  };
  display(1000 + delayMs);
  assert(strEq(out.statusText, "Q1 0:03"));

  // A last-second field goal and a clock reset arrive together, after a
  // long solo lock. Another feed refresh moves this event to a new index.
  GameInfo opening = first;
  opening.period = 2;
  opening.clockSec = 900;
  opening.awayScore = 10;
  strcpy(opening.statusText, "Q2 15:00");
  GameInfo change = opening;
  normalizeQuarterBreak(buffer.latest(board[0], 0), change);
  assert(!holdRegression(first, change));
  buffer.focus(board, 0, change, s, 41000);
  if (!delayMs) display(41000);
  feed = {other, opening};
  normalizeQuarterBreak(buffer.latest(board[0], 0), feed[1]);
  buffer.publish(board, feed, s, 43000);
  if (delayMs) {
    display(41000 + delayMs - 1);
    assert(strEq(out.statusText, "Q1 0:03") && out.awayScore == 7);
  }
  if (delayMs) display(41000 + delayMs);
  assert(strEq(out.key, other.key) && elapsed == 0 && rotation.cycle.size() == 1);
  // The portal retains the quarter-end score for a manual pin. The automatic
  // rotation leaves it out as soon as the broadcast delay expires.
  assert(board[1].awayScore == 10 && board[1].homeScore == 10);
  assert(board[1].state == GS_BREAK && strEq(board[1].statusText, "END Q1"));
  display(44000 + delayMs);
  assert(strEq(out.key, other.key) && elapsed == 3000);
  display(45000 + delayMs, true);
  assert(strEq(out.key, other.key));  // Next also skips the break.
  GameInfo resumed = opening;
  resumed.clockSec = 899;
  strcpy(resumed.statusText, "Q2 14:59");
  normalizeQuarterBreak(buffer.latest(board[1], 1), resumed);
  buffer.focus(board, 1, resumed, s, 60000);
  if (delayMs) {
    display(60000 + delayMs - 1);
    assert(strEq(out.key, other.key));
  }
  display(60000 + delayMs);
  assert(strEq(out.key, first.key) && strEq(out.statusText, "Q2 14:59") && out.state == GS_LIVE && !elapsed);
}

// Replays USC vs Ole Miss (401874430) Q1 -> END Q1 -> Q2 15:00 Play 1 (26-yd Rush):
// a new live play arriving while already in END Q1 must resume immediately at Q2 15:00
// instead of staying on break until Play 2 moves the clock.
static void quarterOpeningPlayResume(uint32_t delayMs) {
  BroadcastBuffer buffer;
  BroadcastSettings s;
  s.mode = delayMs ? SyncMode::Custom : SyncMode::Off;
  s.seconds = delayMs / 1000;
  GameTimeouts timeouts;
  RotationEngine rotation;

  GameInfo usc = live("1:401874430", L_CFB, "ESPN");
  usc.isFavorite = false;
  usc.isPrimetime = true;
  usc.period = 1;
  usc.clockSec = 12;
  usc.awayScore = 10;
  usc.homeScore = 0;
  usc.possessionSide = 2;
  strcpy(usc.clockText, "0:12");
  strcpy(usc.statusText, "Q1 0:12");
  strcpy(usc.lastPlayId, "401874430181");
  usc.timeoutPlay = TimeoutPlay::FirstDown;
  usc.observedMs = 1000;

  GameInfo ucla = live("1:401874396", L_CFB, "CBS");
  ucla.isFavorite = false;
  ucla.isSpotlight = true;
  ucla.period = 3;
  ucla.clockSec = 325;
  strcpy(ucla.statusText, "Q3 5:25");
  ucla.observedMs = 1000;

  std::vector<GameInfo> board, feed = {usc, ucla};
  buffer.publish(board, feed, s, 1000, true);
  timeouts.select(board, {0, 1}, board, buffer, 1000);

  GameInfo out;
  uint32_t elapsed = 0;
  auto display = [&](uint32_t t) {
    timeouts.expire(board, buffer, t);
    buffer.release(board, t);
    board[1].observedMs = t;
    assert(rotation.current(board, t, 7000, out, elapsed));
  };

  display(2000);
  assert(strEq(out.key, usc.key));

  // End of Q1 arrives as GS_BREAK (END Q1) with End Period play ID.
  GameInfo endQ1 = usc;
  endQ1.state = GS_BREAK;
  endQ1.clockSec = 0;
  strcpy(endQ1.clockText, "0:00");
  strcpy(endQ1.statusText, "END Q1");
  strcpy(endQ1.lastPlayId, "401874430188");
  endQ1.timeoutPlay = timeoutPlayFor(L_CFB, "End Period", nullptr, 1);
  endQ1.observedMs = endQ1.lastFastPollMs = 20000;
  normalizeQuarterBreak(buffer.latest(board[0], 0), endQ1);
  buffer.focus(board, 0, endQ1, s, 20000, [&](GameInfo& sample) { timeouts.observe(sample, true, 20000); });

  // ESPN rolls status to Q2 15:00 during the break while still reporting the same End Period play.
  GameInfo breakRoll = usc;
  breakRoll.state = GS_LIVE;
  breakRoll.period = 2;
  breakRoll.clockSec = 900;
  strcpy(breakRoll.clockText, "15:00");
  strcpy(breakRoll.statusText, "Q2 15:00");
  strcpy(breakRoll.lastPlayId, "401874430188");
  breakRoll.timeoutPlay = timeoutPlayFor(L_CFB, "End Period", nullptr, 1);
  breakRoll.observedMs = breakRoll.lastFastPollMs = 24000;
  normalizeQuarterBreak(buffer.latest(board[0], 0), breakRoll);
  assert(breakRoll.state == GS_BREAK && strEq(breakRoll.statusText, "END Q1"));
  buffer.focus(board, 0, breakRoll, s, 24000, [&](GameInfo& sample) { timeouts.observe(sample, true, 24000); });

  // Stale CDN node returning an older Q1 play ID at Q2 15:00 must stay in END Q1.
  GameInfo stalePlay = breakRoll;
  stalePlay.state = GS_LIVE;
  stalePlay.period = 2;
  stalePlay.clockSec = 900;
  strcpy(stalePlay.clockText, "15:00");
  strcpy(stalePlay.statusText, "Q2 15:00");
  strcpy(stalePlay.lastPlayId, "401874430181");
  stalePlay.timeoutPlay = timeoutPlayFor(L_CFB, "Pass Reception", nullptr, 1);
  stalePlay.observedMs = stalePlay.lastFastPollMs = 28000;
  normalizeQuarterBreak(buffer.latest(board[0], 0), stalePlay);
  assert(stalePlay.state == GS_BREAK && strEq(stalePlay.statusText, "END Q1"));
  buffer.focus(board, 0, stalePlay, s, 28000, [&](GameInfo& sample) { timeouts.observe(sample, true, 28000); });

  // During the Q1 commercial break, the board rotates to UCLA vs SMU.
  display(28000 + delayMs);
  assert(strEq(out.key, ucla.key));

  // Play 1 of Q2 (401874430192: 26-yard Rush, clock stays 15:00) must immediately resume Q2 15:00.
  GameInfo play1 = usc;
  play1.state = GS_LIVE;
  play1.period = 2;
  play1.clockSec = 900;
  strcpy(play1.clockText, "15:00");
  strcpy(play1.statusText, "Q2 15:00");
  strcpy(play1.lastPlayId, "401874430192");
  play1.timeoutPlay = timeoutPlayFor(L_CFB, "Rush", nullptr, 1);
  play1.observedMs = play1.lastFastPollMs = 60000;
  normalizeQuarterBreak(buffer.latest(board[0], 0), play1);
  assert(play1.state == GS_LIVE && play1.period == 2 && play1.clockSec == 900 && strEq(play1.statusText, "Q2 15:00"));
  assert(!holdRegression(buffer.latest(board[0], 0), play1));
  buffer.focus(board, 0, play1, s, 60000, [&](GameInfo& sample) { timeouts.observe(sample, true, 60000); });

  if (delayMs) {
    display(60000 + delayMs - 1);
    assert(strEq(out.key, ucla.key));
  }
  display(60000 + delayMs);
  assert(strEq(out.key, usc.key) && out.state == GS_LIVE && strEq(out.statusText, "Q2 15:00") && !elapsed);
}

// Oregon at Penn State (401922068): both event and league feeds kept the
// 0:01 turnover as the last play and reported Q2 0:00 IN_PROGRESS at 38-22.
static void missingBasketballHalftime(uint32_t delayMs) {
  BroadcastBuffer buffer;
  BroadcastSettings settings;
  settings.mode = delayMs ? SyncMode::Custom : SyncMode::Off;
  settings.seconds = delayMs / 1000;
  RotationEngine rotation;
  GameInfo ducks = live("3:401922068", L_WCBB);
  ducks.period = 2;
  ducks.clockSec = 0;
  ducks.awayScore = 38;
  ducks.homeScore = 22;
  strcpy(ducks.clockText, "0:00");
  strcpy(ducks.statusText, "Q2 0:00");
  strcpy(ducks.lastPlayId, "401922068123741188");
  ducks.timeoutPlay = timeoutPlayFor(L_WCBB, "Lost Ball Turnover");
  ducks.observedMs = ducks.lastClockChangeMs = 1000;
  GameInfo hockey = live("7:401893042", L_NHL);
  hockey.isFavorite = false;
  hockey.observedMs = 1000;
  std::vector<GameInfo> board, feed = {ducks, hockey};
  buffer.publish(board, feed, settings, 1000, true);
  auto show = [&](uint32_t now, const char* expected) {
    buffer.release(board, now);
    GameInfo out;
    uint32_t elapsed;
    assert(rotation.current(board, now, 10000, out, elapsed));
    assert(strEq(out.key, expected));
  };
  auto poll = [&](GameInfo sample, uint32_t now) {
    GameInfo old = buffer.latest(board[0], 0);
    sample.observedMs = now;
    normalizeQuarterBreak(old, sample);
    assert(!holdRegression(old, sample));
    buffer.focus(board, 0, sample, settings, now);
    return sample;
  };
  show(1000, ducks.key);
  for (uint32_t t : {4000u, 7000u, 10000u, 12999u})
    assert(poll(ducks, t).state == GS_LIVE);
  auto half = poll(ducks, 13000);
  assert(half.state == GS_BREAK && half.isHalftime && strEq(half.statusText, "HALF"));
  assert(poll(ducks, 16000).state == GS_BREAK);
  if (delayMs) show(13000 + delayMs - 1, ducks.key);
  show(13000 + delayMs, hockey.key);
  assert(board[0].awayScore == 38 && board[0].homeScore == 22);
  GameInfo third = ducks;
  third.period = 3;
  third.clockSec = 600;
  strcpy(third.clockText, "10:00");
  strcpy(third.statusText, "Q3 10:00");
  assert(poll(third, 40000).state == GS_BREAK);
  third.timeoutPlay = TimeoutPlay::Substitution;
  strcpy(third.lastPlayId, "401922068123741190");
  assert(poll(third, 43000).state == GS_BREAK);
  third.timeoutPlay = TimeoutPlay::Other;
  strcpy(third.lastPlayId, "401922068123741192");
  assert(poll(third, 46000).state == GS_LIVE);
  if (delayMs) show(46000 + delayMs - 1, hockey.key);
  show(46000 + delayMs, ducks.key);
  assert(board[0].period == 3 && !board[0].isHalftime);
}

// Play resumes partway through the second result. The raw restart,
// a reordered sweep, and the first released Q3 frame are distinct events.
static void halftimeRecapTimeline(uint32_t delayMs) {
  const time_t today = 1797091200;
  BroadcastSettings settings;
  settings.mode = delayMs ? SyncMode::Custom : SyncMode::Off;
  settings.seconds = delayMs / 1000;
  BroadcastBuffer buffer;
  RotationEngine rotation;
  auto game = live("6:BOS-UTA", L_NBA);
  game.isFavorite = false;
  game.period = 2;
  game.startEpoch = today;
  game.observedMs = 1000;
  strcpy(game.statusText, "Q2 0:01");
  auto result = live("6:final1", L_NBA);
  result.state = GS_FINAL;
  result.startEpoch = today - 3600;
  strcpy(result.statusText, "FINAL");
  auto other = result;
  strcpy(other.key, "6:final2");
  other.isFavorite = false;
  std::vector<GameInfo> board, feed{game, result, other};
  buffer.publish(board, feed, settings, 1000, true);
  GameInfo out;
  uint32_t elapsed;
  auto display = [&](uint32_t now, const char* key) {
    buffer.release(board, now);
    assert(rotation.current(board, now, 7000, out, elapsed, nullptr, false, nullptr, nullptr, nullptr, false, today));
    assert(strEq(out.key, key));
  };
  display(1000, game.key);
  game.state = GS_BREAK;
  game.isHalftime = true;
  game.observedMs = 5000;
  strcpy(game.statusText, "HALF");
  buffer.focus(board, 0, game, settings, 5000);
  feed = {other, result, game};
  buffer.publish(board, feed, settings, 6000);
  auto restart = [&]() {
    game.state = GS_LIVE;
    game.isHalftime = false;
    game.period = 3;
    game.clockSec = 719;
    game.observedMs = 21000;
    game.homeScore += 2;
    strcpy(game.statusText, "Q3 11:59");
    buffer.focus(board, 2, game, settings, 21000);
  };
  if (delayMs) {
    // With 20s/60s sync, the full break is already queued.
    restart();
    display(5000 + delayMs - 1, game.key);
    assert(out.state == GS_LIVE && rotation.cycle.size() == 1);
  }
  display(5000 + delayMs, game.key);
  assert(out.isHalftime && !elapsed && rotation.cycle.size() == 3);
  display(12000 + delayMs, result.key);
  assert(!elapsed && !out.wentFinalMs);
  display(19000 + delayMs, other.key);
  assert(!elapsed);
  if (delayMs) {
    display(21000 + delayMs - 1, other.key);
    assert(board[2].state == GS_BREAK && board[2].homeScore == 61 && elapsed == 1999);
  } else restart();
  display(21000 + delayMs, game.key);
  assert(out.state == GS_LIVE && out.homeScore == 63 && !elapsed && rotation.cycle.size() == 1);
}

static void delayedFinalLeavesRotation() {
  BroadcastBuffer buffer;
  BroadcastSettings settings;
  settings.mode = SyncMode::Custom;
  settings.seconds = 10;
  RotationEngine rotation;
  std::vector<GameInfo> board, feed = {live("3:1"), live("3:2")};
  feed[1].isFavorite = false;  // Even a one-point finish must wait for the favorite's delayed final.
  buffer.publish(board, feed, settings, 1000);
  buffer.release(board, 11000);
  GameInfo out;
  uint32_t elapsed;
  bool multiple;
  auto show = [&](uint32_t now, const char* expected, bool expectMultiple) {
    buffer.release(board, now);
    assert(rotation.current(board, now, 10000, out, elapsed, &multiple));
    assert(multiple == expectMultiple && out.state == GS_LIVE && strEq(out.key, expected));
  };
  show(11000, "3:1", false);
  feed[0].state = GS_FINAL;
  feed[0].observedMs = 12000;
  buffer.publish(board, feed, settings, 12000);
  assert(board[0].finalPending);
  show(21999, "3:1", false);
  // Delayed final releases at 22000: stays on screen flashing FINAL for FRESH_FINAL_HOLD_MS, then leaves rotation.
  buffer.release(board, 22000);
  assert(rotation.current(board, 22000, 10000, out, elapsed, &multiple));
  assert(!multiple && out.state == GS_FINAL && strEq(out.key, "3:1") && elapsed == 0);
  buffer.release(board, 36999);
  assert(rotation.current(board, 36999, 10000, out, elapsed, &multiple));
  assert(out.state == GS_FINAL && strEq(out.key, "3:1"));
  show(37000, "3:2", false);
  assert(board[0].state == GS_FINAL && elapsed == 0);
}

static void interruptedSweep() {
  BroadcastBuffer buffer;
  BroadcastSettings s;
  s.mode = SyncMode::Custom;
  s.seconds = 10;
  GameInfo original = live("3:1");
  original.period = 1;
  original.clockSec = 5;
  original.observedMs = 0xfffff000u;
  std::vector<GameInfo> board = {live("3:2"), original, live("3:3")};
  board[0].observedMs = 2500;
  board[2].state = GS_PRE;
  GameInfo fresh = original;
  fresh.observedMs = 1000;  // crossed millis rollover
  fresh.period = 2;
  fresh.clockSec = 600;
  fresh.homeScore += 3;
  normalizeQuarterBreak(original, fresh);
  GameInfo stale = board[0];
  stale.observedMs = 1500;  // focus poll already overtook it
  stale.homeScore += 2;
  GameInfo other = live("3:4");
  other.observedMs = 3000;
  GameInfo upcoming = live("3:3");
  upcoming.observedMs = 3000;
  std::vector<GameInfo> samples = {fresh, stale, other, upcoming};
  assert(buffer.refreshLive(board, samples, s, 4000));
  assert(board.size() == 3 && strEq(board[0].key, "3:2") && strEq(board[1].key, "3:1"));
  assert(board[0].homeScore == 61 && board[0].observedMs == 2500 && board[2].state == GS_PRE);
  assert(!buffer.refreshLive(board, samples, s, 5000));
  assert(buffer.latest(board[1], 1).homeScore == 64 && board[1].observedMs == 1000);
  buffer.release(board, 10999);
  assert(board[1].state == GS_LIVE && board[1].homeScore == 61);
  buffer.release(board, 11000);
  assert(board[1].state == GS_BREAK && strEq(board[1].statusText, "END Q1") && board[1].homeScore == 64);
  fresh.state = GS_FINAL;
  fresh.observedMs = 12000;
  assert(buffer.refreshLive(board, {fresh}, s, 13000) && board[1].finalPending);
  original.observedMs = 15000;
  assert(!buffer.refreshLive(board, {original}, s, 15000));
  buffer.release(board, 22000);
  assert(board[1].state == GS_FINAL);
}

static void startupFavorite() {
  BoardStartup startup;
  BroadcastBuffer buffer;
  BroadcastSettings s;
  s.mode = SyncMode::Automatic;
  RotationEngine rotation;
  std::vector<GameInfo> board;
  board.reserve(HARD_MAX_BOARD_GAMES);
  auto* storage = board.data();
  GameInfo favorite = live("3:11");
  strcpy(favorite.eventId, "11");
  assert(!startup.canStartLive(favorite));  // no observation
  favorite.observedMs = 1000;
  GameInfo other = live("0:12", L_NFL, "ABC");
  other.isPrimetime = true;
  other.isFavorite = false;
  other.observedMs = 1000;
  strcpy(other.eventId, "12");
  assert(!startup.canStartLive(other));
  for (auto state : {GS_PRE, GS_FINAL, GS_BREAK, GS_LIVE}) {
    favorite.state = state;
    assert(startup.canStartLive(favorite) == (state == GS_LIVE));
  }
  assert(buffer.appendNew(board, favorite, s, 1200));
  startup.startedLive = true;
  assert(startup.canStartLive(favorite) && !startup.canRotate());
  assert(!buffer.appendNew(board, favorite, s, 1300));
  GameInfo card;
  uint32_t elapsed, dwell;
  auto display = [&](uint32_t now, const char* pin = "", bool next = false) {
    buffer.release(board, now);
    return startup.canDisplay(board, pin) &&
           rotation.current(board, now, 7000, card, elapsed, nullptr, next, &dwell, pin, nullptr,
                            false, 0, !startup.canRotate());
  };
  assert(display(2000) && card.syncing && !card.homeScore);
  // A focus poll arrives while the first sweep is still running.
  favorite.observedMs = 5100;
  favorite.homeScore = 64;
  assert(buffer.refreshLive(board, {favorite}, s, 5100));
  std::vector<GameInfo> feed = {other, favorite};
  buffer.publish(board, feed, s, 6000);
  startup.finishPoll(true, false, true);
  assert(display(7000) && strEq(card.key, "3:11") && elapsed == 5000 && card.syncing);
  assert(display(16000) && !card.syncing && card.homeScore == 61);
  startup.finishPoll(false, true, true); // interrupted by a settings save
  assert(display(18000) && card.homeScore == 61 && elapsed == 16000);
  std::reverse(feed.begin(), feed.end());
  buffer.publish(board, feed, s, 19000);
  startup.finishPoll(true, false, true);
  assert(display(20100) && card.homeScore == 64 && elapsed == 18100 && strEq(card.key, "3:11"));
  assert(board.data() == storage && startup.canRotate());

  // A conference-only favorite can join an already published first sweep.
  startup = BoardStartup{};
  startup.finishPoll(true, false, true);
  rotation = RotationEngine{};
  feed = {other};
  buffer.publish(board, feed, s, 21000);
  assert(!display(21000));
  assert(buffer.appendNew(board, favorite, s, 22000));
  startup.startedLive = true;
  assert(display(22000) && strEq(card.key, "3:11"));
  assert(display(23000, "", true) && strEq(card.key, "3:11"));
  assert(display(23033) && strEq(card.key, "3:11") && elapsed == 33);
  assert(display(24000, "3:11") && strEq(card.key, "3:11"));
  favorite.state = GS_FINAL;
  favorite.observedMs = 25000;
  buffer.focus(board, 1, favorite, s, 25000);
  assert(display(39999) && strEq(card.key, "3:11") && card.state == GS_LIVE);
  assert(display(40000) && strEq(card.key, "3:11") && card.state == GS_FINAL && elapsed == 0);
  assert(display(55000) && strEq(card.key, "0:12"));
  other.state = GS_PRE;
  feed = {other};
  buffer.publish(board, feed, s, 56000);
  assert(!display(56000)); // no speculative idle rotation
  assert(display(57000, "0:12") && card.state == GS_PRE);
  startup.finishPoll(false, false, true);
  assert(display(58000) && startup.stage == BoardStartup::Fallback);
}

static void capacity() {
  BroadcastSettings s;
  s.mode = SyncMode::Custom;
  s.seconds = 60;
  BroadcastBuffer buffer;
  std::vector<GameInfo> board, feed;
  for (int i = 0; i < HARD_MAX_BOARD_GAMES; ++i) {
    char key[16];
    snprintf(key, sizeof(key), "3:%d", i);
    feed.push_back(live(key));
  }
  for (unsigned n = 1; n <= 20; ++n) {
    for (auto& g : feed) g.homeScore = 60 + n;
    std::reverse(feed.begin(), feed.end());
    buffer.publish(board, feed, s, n * 1000);
    for (size_t i = 0; i < board.size(); ++i) {
      assert(board[i].syncing && !board[i].homeScore);
      assert(buffer.latest(board[i], i).homeScore == int(60 + n));
    }
  }
  assert(!buffer.appendNew(board, live("0:99"), s, 21000));
  buffer.release(board, 61000);
  for (auto& g : board) assert(!g.syncing && g.homeScore == 61);
  buffer.release(board, 79999);
  for (auto& g : board) assert(g.homeScore < 80);
  buffer.release(board, 80000);
  for (auto& g : board) assert(g.homeScore == 80);
  feed.clear();
  buffer.publish(board, feed, s, 81000);
  assert(board.empty());
}

static void firstVisibleTurn() {
  BroadcastSettings delays;
  delays.mode = SyncMode::Custom;
  delays.seconds = 60;
  BroadcastBuffer buffer;
  RotationEngine rotation;
  std::vector<GameInfo> board;
  std::vector<GameInfo> feed = {live("3:1"), live("3:2")};
  buffer.publish(board, feed, delays, 1000);
  GameInfo card;
  uint32_t elapsed, dwell;
  bool firstGameShown = false;
  auto visible = [&](uint32_t now) {
    buffer.release(board, now);
    if (!firstGameShown) rotation.slotStart = now;
    assert(rotation.current(board, now, 7000, card, elapsed, nullptr, false, &dwell));
    if (!firstGameShown && card.syncing) return false;
    firstGameShown = true;
    return true;
  };
  assert(!visible(1000) && strEq(card.key, "3:1"));
  std::reverse(feed.begin(), feed.end());
  buffer.publish(board, feed, delays, 12000);
  for (uint32_t now : {13000U, 23000U, 45000U, 60999U}) {
    assert(!visible(now) && strEq(card.key, "3:1"));
  }
  assert(visible(61000) && strEq(card.key, "3:1") && elapsed == 0 && dwell == 21000);
  assert(visible(81999) && strEq(card.key, "3:1") && elapsed == 20999);
  assert(visible(82000) && strEq(card.key, "3:2") && elapsed == 0);
}

static void incrementalFavorites() {
  BoardStartup startup;
  BroadcastBuffer buffer;
  BroadcastSettings delays;
  delays.mode = SyncMode::Automatic;
  RotationEngine rotation;
  GamePriority rules;
  std::vector<GameInfo> board;
  board.reserve(HARD_MAX_BOARD_GAMES);
  auto first = live("2:1", L_CBB, "ESPN");
  auto second = live("2:2", L_CBB, "ESPN+");
  strcpy(first.eventId, "1");
  strcpy(second.eventId, "2");
  first.observedMs = 1000;
  second.observedMs = 3000;
  auto join = [&](GameInfo game) {
    assert(startup.canStartLive(game, rules));
    assert(buffer.appendNew(board, game, delays, game.observedMs));
    startup.startedLive = true;
  };
  GameInfo card;
  uint32_t elapsed;
  bool multiple;
  auto show = [&](uint32_t now) {
    buffer.release(board, now);
    assert(rotation.current(board, now, 10000, card, elapsed, &multiple, false, nullptr, nullptr,
                            nullptr, false, 0, !startup.canRotate(), rules));
  };
  join(first);
  show(1000);
  assert(!multiple && strEq(card.key, first.key));
  join(second);
  show(3000);
  assert(multiple && elapsed == 2000 && strEq(card.key, first.key));
  assert(board[1].syncing && !board[1].homeScore);
  assert(!buffer.appendNew(board, first, delays, 4000));
  show(31000);
  assert(!card.syncing && strEq(card.key, second.key) && !startup.canRotate());
  auto feed = std::vector<GameInfo>{second, first};
  buffer.publish(board, feed, delays, 32000);
  startup.finishPoll(true, false, true);
  show(32000);
  assert(strEq(card.key, second.key) && elapsed == 1000 && board.size() == 2);
  startup.finishPoll(true, false, true);
  assert(!startup.canStartLive(first, rules));
}

static void fastBootImmediateScoreThenDelay() {
  BroadcastSettings s;
  s.mode = SyncMode::Custom;
  s.seconds = 20;
  BroadcastBuffer buffer;
  std::vector<GameInfo> board;
  board.reserve(HARD_MAX_BOARD_GAMES);

  // Boot Pass 1: live game discovered via onLiveFocus shows immediately with zero delay.
  GameInfo g1 = live("2:101", L_CBB, "ESPN+");
  g1.observedMs = 5000;
  assert(buffer.appendNew(board, g1, s, 5000, true));
  assert(board.size() == 1 && !board[0].syncing);
  assert(board[0].awayScore == 60 && board[0].homeScore == 61 && board[0].possessionSide == 1);
  assert(board[0].syncDelaySec == 20 && !board[0].lastScoreChangeMs);

  // Subsequent score update on that same game IS delayed by the full 20 seconds.
  GameInfo g1Next = g1;
  g1Next.homeScore = 64;
  g1Next.possessionSide = 2;
  g1Next.observedMs = 8000;
  strcpy(g1Next.statusText, "4Q 1:05");
  buffer.focus(board, 0, g1Next, s, 8000);
  buffer.release(board, 27999);
  assert(!board[0].syncing && board[0].homeScore == 61 && board[0].possessionSide == 1 && !board[0].lastScoreChangeMs);

  // Boot Pass 2 publishes a second newly discovered live game while g1's update is still queued:
  // g2 shows immediately, while g1 keeps its delayed baseline until t=28000.
  GameInfo g2 = live("6:202", L_NBA, "TNT");
  g2.isFavorite = false;
  g2.awayScore = 88;
  g2.homeScore = 91;
  g2.observedMs = 10000;
  std::vector<GameInfo> feed = {g2, g1Next};
  buffer.publish(board, feed, s, 10000, true);
  assert(board.size() == 2);
  assert(strEq(board[0].key, "6:202") && !board[0].syncing && board[0].awayScore == 88 && board[0].homeScore == 91);
  assert(strEq(board[1].key, "2:101") && !board[1].syncing && board[1].homeScore == 61);
  buffer.release(board, 28000);
  assert(board[1].homeScore == 64 && board[1].possessionSide == 2 && board[1].lastScoreChangeMs == 28000);

  // Subsequent final transition on g2 is also delayed by 20s.
  GameInfo g2Fin = g2;
  g2Fin.state = GS_FINAL;
  g2Fin.homeScore = 93;
  g2Fin.observedMs = 30000;
  strcpy(g2Fin.statusText, "FINAL");
  buffer.focus(board, 0, g2Fin, s, 30000);
  buffer.release(board, 49999);
  assert(board[0].state == GS_LIVE && board[0].homeScore == 91 && board[0].finalPending);
  buffer.release(board, 50000);
  assert(board[0].state == GS_FINAL && board[0].homeScore == 93 && !board[0].finalPending);

  // After startup is Ready (immediateInitial=false), a newly tipped-off game still delays via SYNCING.
  GameInfo g3 = live("7:303", L_NHL, "ESPN");
  g3.observedMs = 55000;
  feed = {g3};
  buffer.publish(board, feed, s, 55000, false);
  assert(board[0].syncing && !board[0].homeScore);
  buffer.release(board, 75000);
  assert(!board[0].syncing && board[0].homeScore == 61);
}

int main() {
  gamePrioritySettings();
  standardDelay();
  settings();
  timing();
  changes();
  displayAndRotation();
  timeoutEvidence();
  teamBreaks();
  footballBreaks(L_CFB);
  footballBreaks(L_NFL);
  timeoutLimits();
  timeoutTimeline(0);
  timeoutTimeline(15000);
  timeoutTimeline(20000);
  timeoutTimeline(60000);
  queuedTimeoutReturn(false);
  queuedTimeoutReturn(true);
  timeoutCoverageLoss();
  quarterTransition(0);
  quarterTransition(10000);
  quarterOpeningPlayResume(0);
  quarterOpeningPlayResume(20000);
  missingBasketballHalftime(0);
  missingBasketballHalftime(20000);
  halftimeRecapTimeline(0);
  halftimeRecapTimeline(20000);
  halftimeRecapTimeline(60000);
  delayedFinalLeavesRotation();
  interruptedSweep();
  startupFavorite();
  firstVisibleTurn();
  incrementalFavorites();
  fastBootImmediateScoreThenDelay();
  capacity();
  printf("Broadcast sync tests passed (%u bytes of queue storage)\n", unsigned(sizeof(BroadcastBuffer)));
}
