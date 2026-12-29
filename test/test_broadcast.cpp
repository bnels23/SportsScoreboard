#include <cassert>
#include <cstdio>
#define ENABLE_SERIAL_STREAM 0
#include "BroadcastSync.h"
#include "BroadcastJson.h"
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

static void settings() {
  BroadcastSettings s;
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
  assert(rotation.current(board, 32000, 10000, visible, elapsed) && strEq(visible.key, "3:1"));
  assert(visible.lastScoreChangeMs == 32000 && visible.homeScore == 63);
  renderer.drawGame(visible, 32000, 0);
  fb.toRgb565(after);
  assert(memcmp(before, after, sizeof(before)) != 0);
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
  assert(strEq(out.key, first.key) && out.awayScore == 10 && out.homeScore == 10);
  assert(out.state == GS_BREAK && strEq(out.statusText, "END Q1") && elapsed == 0);
  display(44000 + delayMs);
  assert(strEq(out.statusText, "END Q1") && elapsed == 3000);
  display(45000 + delayMs, true);
  assert(strEq(out.key, other.key));  // Manual Next still works during a break.
  GameInfo resumed = opening;
  resumed.clockSec = 899;
  strcpy(resumed.statusText, "Q2 14:59");
  normalizeQuarterBreak(buffer.latest(board[1], 1), resumed);
  buffer.focus(board, 1, resumed, s, 60000);
  display(60000 + delayMs);
  assert(strEq(out.key, first.key) && strEq(out.statusText, "Q2 14:59") && out.state == GS_LIVE);
}

static void delayedFinalLeavesRotation() {
  BroadcastBuffer buffer;
  BroadcastSettings settings;
  settings.mode = SyncMode::Custom;
  settings.seconds = 10;
  RotationEngine rotation;
  std::vector<GameInfo> board, feed = {live("3:1"), live("3:2")};
  feed[1].isFavorite = false;  // A one-point game with 78 seconds left qualifies for a peek.
  buffer.publish(board, feed, settings, 1000);
  buffer.release(board, 11000);
  GameInfo out;
  uint32_t elapsed;
  bool multiple;
  auto show = [&](uint32_t now, const char* expected, bool bothLive) {
    buffer.release(board, now);
    assert(rotation.current(board, now, 10000, out, elapsed, &multiple));
    assert(multiple == bothLive && out.state == GS_LIVE && strEq(out.key, expected));
  };
  show(11000, "3:1", true);
  feed[0].state = GS_FINAL;
  feed[0].observedMs = 12000;
  buffer.publish(board, feed, settings, 12000);
  assert(board[0].finalPending);
  show(21999, "3:1", true);
  show(22000, "3:2", false);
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

int main() {
  settings();
  timing();
  changes();
  displayAndRotation();
  quarterTransition(0);
  quarterTransition(10000);
  delayedFinalLeavesRotation();
  interruptedSweep();
  capacity();
  printf("Broadcast sync tests passed (%u bytes of queue storage)\n", unsigned(sizeof(BroadcastBuffer)));
}
