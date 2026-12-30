#include <cassert>
#include <cstdio>
#define ENABLE_SERIAL_STREAM 0
#include "BroadcastSync.h"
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

static void startupFavorite() {
  BoardStartup startup;
  BroadcastBuffer buffer;
  BroadcastSettings s;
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
  assert(display(40000) && strEq(card.key, "0:12"));
  other.state = GS_PRE;
  feed = {other};
  buffer.publish(board, feed, s, 41000);
  assert(!display(41000)); // no speculative idle rotation
  assert(display(42000, "0:12") && card.state == GS_PRE);
  startup.finishPoll(false, false, true);
  assert(display(43000) && startup.stage == BoardStartup::Fallback);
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

int main() {
  gamePrioritySettings();
  settings();
  timing();
  changes();
  displayAndRotation();
  quarterTransition(0);
  quarterTransition(10000);
  delayedFinalLeavesRotation();
  interruptedSweep();
  startupFavorite();
  firstVisibleTurn();
  incrementalFavorites();
  capacity();
  printf("Broadcast sync tests passed (%u bytes of queue storage)\n", unsigned(sizeof(BroadcastBuffer)));
}
