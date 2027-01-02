#include <cassert>
#include <cstdio>
#include <type_traits>
#include <vector>

#define ENABLE_SERIAL_STREAM 0
#define USE_HUB75 0
#include "../include/Config.h"
#include "../include/FrameBuffer.h"
#include "../include/TeamColors.h"
#include "../include/DisplayRenderer.h"
#include "../include/RotationEngine.h"

// Compile-time proof that GameInfo contains ZERO dynamic String/heap members!
static_assert(std::is_trivially_copyable<GameInfo>::value,
              "GameInfo must be trivially copyable (no heap String members) to prevent ESP32 heap fragmentation");

#include "../include/ReleaseRules.h"
#include "../include/GameSelection.h"

static void testBoundedFeed() {
  std::vector<GameInfo> games;
  games.reserve(12);
  const auto* storage = games.data();
  for (int i = 0; i < 128; ++i) {
    GameInfo g;
    snprintf(g.key, sizeof(g.key), "1:%d", i);
    g.state = GS_LIVE;
    g.priority = i;
    g.observedMs = 1000;
    g.isFavorite = i == 127;
    retainGame(games, g, 12, 8);
    assert(games.data() == storage && games.size() <= 12);
  }
  std::sort(games.begin(), games.end(), higherPriority);
  assert(games.size() == 12 && games.front().isFavorite && games.back().priority == 116);
  GameInfo update = games.front();
  update.homeScore = 87;
  retainGame(games, update, 12, 8);
  assert(games.front().homeScore == 87 && games.size() == 12);
  assert(!staleBoard(150999, 150998, games));
  assert(staleBoard(151001, 151000, games));  // Other successful polls cannot mask a stale game.
  assert(liveSweepWait(games, 10000, 60000) == 60000);
  assert(liveSweepWait(games, 51000, 60000) == 25000);
  assert(liveSweepWait(games, 72000, 60000) == 15000);
  assert(liveSweepWait(games, 10000, 20000) == 20000);
  GameInfo previous = games[0];
  previous.observedMs = 0xfffffff0;
  assert(liveSweepWait({previous}, 49984, 60000) == 25000);
  previous.state = GS_FINAL;
  assert(liveSweepWait({previous}, 49984, 60000) == 60000);
  assert(!scoresExpired(3, 0xfffffffcU, true));
  assert(!scoresExpired(5000, 5001, true));  // Cross-core sample straddled refresh.
  games.clear();
  for (int i = 0; i < 40; ++i) {
    GameInfo g;
    snprintf(g.key, sizeof(g.key), "0:%d", i);
    g.state = GS_PRE;
    g.priority = i;
    retainGame(games, g, 12, 8);
  }
  assert(games.size() == 8);
  assert(!staleBoard(300001, 1, games) && staleBoard(400001, 1, games));
  printf("[PASS] bounded live feed, late favorites, idle and stale scores\n");
}

static void testGenericDefaultsAndBrightness() {
  Settings s = defaultSettings();
  assert(s.favorites.empty());
  assert(!s.userCustomized);
  assert(MIN_BRIGHTNESS == 10);
  assert(MAX_BRIGHTNESS == 220);
  assert(s.brightness >= MIN_BRIGHTNESS && s.brightness <= MAX_BRIGHTNESS);
  printf("[PASS] generic defaults & brightness cap\n");
}

static void testBootFetchOrder() {
  Settings s = defaultSettings();
  uint8_t order[L_COUNT] = {L_NFL, L_WCBB, L_NBA, L_MLB, L_CBB, L_CFB, L_WNBA, L_NHL, L_PGA};
  memcpy(s.leagueOrder, order, L_COUNT);
  assert(prioritizeFavoriteLeagues(order, s) == 0);
  assert(!memcmp(order, s.leagueOrder, L_COUNT));
  s.favorites = {{L_CBB, "66", "ISU"}, {L_NBA, "7", "DEN"}, {L_WCBB, "2294", "IOWA"},
                 {L_CBB, "2460", "UNI"}};
  assert(prioritizeFavoriteLeagues(order, s) == 2);
  const uint8_t expected[L_COUNT] = {L_WCBB, L_CBB, L_NFL, L_NBA, L_MLB, L_CFB, L_WNBA, L_NHL, L_PGA};
  assert(!memcmp(order, expected, L_COUNT));
  assert(s.leagueOrder[0] == L_NFL && s.leagueOrder[4] == L_CBB);
  memcpy(order, s.leagueOrder, L_COUNT);
  s.gamePriority.shareNfl = true;
  assert(prioritizeFavoriteLeagues(order, s) == 3);
  assert(order[0] == L_NFL && order[1] == L_WCBB && order[2] == L_CBB);
  GameInfo night;
  night.state = GS_LIVE;
  night.observedMs = 1;
  night.league = L_NFL;
  night.startEpoch = 1797091200 + 9*3600;
  strcpy(night.eventId, "100");
  BoardStartup startup;
  assert(!startup.canStartLive(night) && startup.canStartLive(night, s.gamePriority));
  night.startEpoch -= 6*3600;
  night.isPrimetime = true; // A daytime playoff
  assert(!startup.canStartLive(night, s.gamePriority));
  printf("[PASS] favorite leagues fetch first without changing rotation order\n");
}

static void testCopyStrAndLayoutWidths() {
  char buf[6];
  copyStr(buf, sizeof(buf), "123456789");
  assert(strcmp(buf, "12345") == 0);
  copyStr(buf, sizeof(buf), nullptr);
  assert(strcmp(buf, "") == 0);

  // Worst-case IPv4 address must fit comfortably inside 64px in 3x5 font on the splash screen.
  int maxIpW = FrameBuffer::width3x5("255.255.255.255");
  assert(maxIpW > 0 && maxIpW <= MATRIX_W - 8);

  // Live NFL clock + PRIME must fit left-aligned with zero overlap.
  int clkW = FrameBuffer::width5x7Prop("Q4 14:58", 3);
  int primeW = FrameBuffer::width3x5("PRIME");
  assert(1 + clkW + 2 + primeW <= MATRIX_W - 1);

  // Mini 3x5 TODAY + big 5x7 time must fit with clean margins even for worst-case "12:30PM"!
  int miniTodayW = FrameBuffer::width3x5("TODAY") + 4 + FrameBuffer::width5x7Prop("12:30PM", 2);
  assert(miniTodayW <= MATRIX_W - 4);
  assert(FrameBuffer::width5x7Prop("SUN 12:30PM", 3) <= MATRIX_W);
  assert(FrameBuffer::width5x7Prop("SAT DEC 12", 3) <= MATRIX_W);
  printf("[PASS] copyStr, splash IP (%dpx), live PRIME (%d+%dpx), & mini-TODAY (%dpx)\n",
         maxIpW, clkW, primeW, miniTodayW);
}

static void testStaleRegressionGuard() {
  GameInfo cur, cand;
  cur.league = L_NFL;
  cur.state = GS_LIVE;
  cur.period = 4;
  cur.clockSec = 668;  // 11:08
  cur.awayScore = 7;
  cur.homeScore = 6;

  // Lagging full-board clock (12:01 = 721s) -> stale!
  cand = cur;
  cand.clockSec = 721;
  assert(isStaleRegression(cur, cand));

  // Score rollback (6 -> 3) -> stale!
  cand = cur;
  cand.homeScore = 3;
  cand.clockSec = 660;
  assert(isStaleRegression(cur, cand));

  // Normal forward progression (11:05, score 7-9) -> accepted!
  cand = cur;
  cand.clockSec = 665;
  cand.homeScore = 9;
  assert(!isStaleRegression(cur, cand));

  // Final -> live rollback -> stale!
  cur.state = GS_FINAL;
  cand.state = GS_LIVE;
  assert(isStaleRegression(cur, cand));
  printf("[PASS] stale CDN/cache regression guard\n");
}

static void testRotationRules() {
  RotationEngine rot;
  std::vector<GameInfo> games;

  // Game 0: non-featured live ranked WBB (like Washington WBB)
  GameInfo g0;
  copyStr(g0.key, sizeof(g0.key), "3:1001");
  g0.league = L_WCBB;
  g0.state = GS_LIVE;
  g0.awayRank = 20;
  g0.isFavorite = false;
  g0.isPrimetime = false;
  games.push_back(g0);

  // Game 1: finished NFL game
  GameInfo g1;
  copyStr(g1.key, sizeof(g1.key), "0:2002");
  g1.league = L_NFL;
  g1.state = GS_FINAL;
  games.push_back(g1);

  GameInfo out;
  uint32_t elapsed = 0;
  bool hasMult = false;
  // One regular live game stays on screen, even when Next is pressed.
  assert(rot.current(games, 1000, 7000, out, elapsed, &hasMult));
  assert(!hasMult);
  assert(strEq(out.key, "3:1001"));
  assert(rot.current(games, 10000, 7000, out, elapsed, &hasMult, true));
  assert(strEq(out.key, "3:1001"));

  // Now mark Game 0 as a favorite -> MUST lock 100% solo!
  games[0].isFavorite = true;
  assert(rot.current(games, 11000, 7000, out, elapsed, &hasMult));
  assert(hasMult == false);
  assert(strEq(out.key, "3:1001"));

  // Freshly finished favorite (< 45s ago) holds on screen for 45s!
  games[0].state = GS_FINAL;
  games[0].wentFinalMs = 20000;
  uint32_t slotDwell = 0;
  assert(rot.current(games, 30000, 7000, out, elapsed, &hasMult, false, &slotDwell));
  assert(strEq(out.key, "3:1001"));
  assert(slotDwell == 45000UL);

  // After the featured hold expires, rotate from the fresh final to 0:2002,
  // and on cycling back to 3:1001 it gets the extended 30s fresh-final dwell!
  assert(rot.current(games, 75000, 7000, out, elapsed, &hasMult, false, &slotDwell));
  assert(hasMult == true);
  assert(strEq(out.key, "0:2002"));
  assert(rot.current(games, 85000, 7000, out, elapsed, &hasMult, true, &slotDwell));
  assert(strEq(out.key, "3:1001"));
  assert(slotDwell == 30000UL);

  // Manual pin overrides rotation cleanly.
  assert(rot.current(games, 90000, 7000, out, elapsed, &hasMult, false, &slotDwell, "0:2002"));
  assert(hasMult == false);
  assert(strEq(out.key, "0:2002"));

  // Clean single pass on a quiet day: 1 favorite + 16 NFL upcoming (today) -> all 16 visited, no heartbeat repeats!
  RotationEngine rotBig;
  std::vector<GameInfo> big;
  time_t wallToday = 1797091200;  // 2026-12-12 16:00:00 UTC (mid-day)
  GameInfo fav;
  copyStr(fav.key, sizeof(fav.key), "2:999");
  fav.league = L_CBB;
  fav.state = GS_FINAL;
  fav.isFavorite = true;
  big.push_back(fav);
  for (int i = 0; i < 16; i++) {
    GameInfo nf;
    snprintf(nf.key, sizeof(nf.key), "0:%d", 5000 + i);
    nf.league = L_NFL;
    nf.state = GS_PRE;
    nf.startEpoch = wallToday + 600 + i * 60;  // all same day
    big.push_back(nf);
  }
  uint32_t t = 1000;
  int seenNfl = 0, seenFav = 0;
  for (int step = 0; step < 17; step++) {
    assert(rotBig.current(big, t, 7000, out, elapsed, &hasMult, step > 0, &slotDwell, nullptr, nullptr, false, wallToday));
    if (out.league == L_NFL) {
      seenNfl++;
      assert(slotDwell == 7000);
    } else if (out.isFavorite) {
      seenFav++;
    }
    t += 5000;
  }
  assert(seenFav == 1 && seenNfl == 16);  // Exact clean single pass: 1 favorite + 16 NFL!
  printf("[PASS] rotation marquee focus, fresh-final dwell, pin, & clean single-pass (%d NFL seen)\n", seenNfl);
}

static void testSemverAndSplashRender() {
  assert(semverNewer("1.2.0", "1.1.1"));
  assert(semverNewer("1.10.0", "1.2.0"));
  assert(!semverNewer("1.2.0", "1.2.0"));
  assert(!semverNewer("1.1.9", "1.2.0"));

  FrameBuffer fb;
  DisplayRenderer r(fb);
  int litIpPixels = 0;
  for (uint32_t ms : {1200U, 120000U, 180000U, 300000U}) {
    r.splash(ms, 1.0f, "192.168.11.42");
    litIpPixels = 0;
    int titlePixels = 0;
    for (int y = 0; y < MATRIX_H; y++) {
      for (int x = 0; x < MATRIX_W; x++) {
        const auto& pixel = fb.px[y][x];
        assert(pixel[0] > 0);  // The entire wave and all lettering contain red.
        if (y >= 24 && y <= 28 && pixel[2] > 100) litIpPixels++;
        if (y >= 5 && y <= 11 && pixel[2] == 255) titlePixels++;
      }
    }
    assert(litIpPixels > 40 && titlePixels > 40);
  }

  // Verify idle clock renders crisp time + divider + date cleanly.
  r.drawIdleClock();
  int litClock = 0;
  for (int y = 0; y < MATRIX_H; y++)
    for (int x = 0; x < MATRIX_W; x++)
      if (fb.px[y][x][0] || fb.px[y][x][1] || fb.px[y][x][2]) litClock++;
  assert(litClock > 120);
  printf("[PASS] semver, splash IP (%d px), & idle clock (%d px)\n", litIpPixels, litClock);
}

static void testMemoryGuardsAndLeagueOrder() {
  assert(MIN_GAMES == 10 && MAX_NONFAV_GAMES == 40 && HARD_MAX_BOARD_GAMES == 52);
  assert(defaultSettings().maxGames == 32);
  uint8_t o[L_COUNT] = {3, 3, 200, 0, 0, 1, 1, 2};
  normalizeLeagueOrder(o);
  uint8_t expect[L_COUNT] = {3, 0, 1, 2, 4, 5, 6, 7, L_PGA};
  for (int i = 0; i < L_COUNT; i++) assert(o[i] == expect[i]);

  auto mk = [](const char* key, LeagueId lg, GameState st, bool fav) {
    GameInfo g;
    copyStr(g.key, sizeof(g.key), key);
    g.league = lg;
    g.state = st;
    g.isFavorite = fav;
    return g;
  };
  std::vector<GameInfo> games;
  games.push_back(mk("0:10", L_NFL, GS_FINAL, false));
  games.push_back(mk("1:11", L_CFB, GS_FINAL, false));
  games.push_back(mk("3:12", L_WCBB, GS_FINAL, false));
  games.push_back(mk("2:13", L_CBB, GS_FINAL, false));
  games.push_back(mk("2:1", L_CBB, GS_FINAL, true));
  uint8_t order[L_COUNT] = {L_WCBB, L_CBB, L_NFL, L_CFB, L_WNBA, L_MLB, L_NBA, L_NHL};

  RotationEngine rot;
  GameInfo out;
  uint32_t elapsed = 0, dw = 0;
  bool multi = false;
  const char* want[5] = {"2:1", "3:12", "2:13", "0:10", "1:11"};
  uint32_t t = 1000;
  for (int i = 0; i < 5; i++) {
    assert(rot.current(games, t, 7000, out, elapsed, &multi, i > 0, &dw, nullptr, order));
    assert(strEq(out.key, want[i]));
    t += 8000;
  }

  // A live non-featured NFL game still outranks finals regardless of league order.
  games.push_back(mk("0:99", L_NFL, GS_LIVE, false));
  RotationEngine rot2;
  assert(rot2.current(games, 1000, 7000, out, elapsed, &multi, false, &dw, nullptr, order));
  assert(strEq(out.key, "0:99"));

  // A partial schedule stays backstage until favorites and conferences are loaded.
  BoardStartup startup;
  assert(!startup.canRotate());
  GameInfo cfpLive = mk("1:cfp", L_CFB, GS_LIVE, false);
  cfpLive.isPrimetime = true;
  cfpLive.observedMs = 1000;
  strcpy(cfpLive.eventId, "9001");
  GamePriority noBoost;
  noBoost.boost[L_CFB] = false;
  assert(startup.canStartLive(cfpLive));
  assert(!startup.canStartLive(cfpLive, noBoost));
  Settings playoff;
  playoff.leagueOn[L_CFB] = true;
  assert(earlyCfbBoard(playoff, true, 11) && earlyCfbBoard(playoff, true, 0));
  assert(!earlyCfbBoard(playoff, false, 11) && !earlyCfbBoard(playoff, true, 4));
  playoff.gamePriority.boost[L_CFB] = false;
  assert(!earlyCfbBoard(playoff, true, 11));
  playoff.gamePriority.boost[L_CFB] = true;
  playoff.leagueOn[L_CFB] = false;
  assert(!earlyCfbBoard(playoff, true, 0));
  cfpLive.isPrimetime = false;
  assert(!startup.canStartLive(cfpLive)); // Ordinary CFB games remain backstage.
  cfpLive.isPrimetime = true;
  startup.startedLive = true;
  assert(!startup.canStartLive(cfpLive)); // A later marquee cannot displace the known startup game.
  cfpLive.isFavorite = true;
  assert(startup.canStartLive(cfpLive, noBoost)); // A playing favorite still joins during discovery.
  startup.startedLive = false;
  startup.finishPoll(false, false, false);
  assert(startup.stage == BoardStartup::Initial);
  RotationEngine rotBoot;
  std::vector<GameInfo> bootGames;
  bootGames.push_back(mk("0:501", L_NFL, GS_PRE, false));
  bootGames.push_back(mk("0:502", L_NFL, GS_PRE, false));
  startup.finishPoll(true, false, true);
  assert(!startup.canRotate() && startup.stage == BoardStartup::Discovering);
  assert(!startup.canDisplay(bootGames, "") && !startup.canDisplay(bootGames, "0:absent"));
  assert(startup.canDisplay(bootGames, "0:502"));
  startup.finishPoll(false, true, true);  // A portal pause is not a failed sweep.
  assert(!startup.canRotate());
  BoardStartup retry = startup;
  retry.finishPoll(false, false, true);
  assert(retry.canRotate() && retry.stage == BoardStartup::Fallback);
  RotationEngine rotRetry;
  assert(rotRetry.current(bootGames, 1000, 7000, out, elapsed, &multi, false, &dw, nullptr, order));
  assert(strEq(out.key, "0:501"));
  bootGames.push_back(mk("2:777", L_CBB, GS_PRE, true));
  startup.finishPoll(true, false, true);
  assert(startup.canRotate());
  assert(rotBoot.current(bootGames, 2000, 7000, out, elapsed, &multi, false, &dw, nullptr, order));
  assert(strEq(out.key, "2:777") && elapsed == 0);
  retry.finishPoll(true, false, true);
  assert(retry.stage == BoardStartup::Ready);
  assert(rotRetry.current(bootGames, 2000, 7000, out, elapsed, &multi, false, &dw, nullptr, order));
  assert(strEq(out.key, "0:501") && elapsed == 1000);  // No mid-slot favorite jump on recovery.
  assert(rotRetry.current(bootGames, 3000, 7000, out, elapsed, &multi, true, &dw, nullptr, order));
  assert(strEq(out.key, "0:502"));
  assert(rotRetry.current(bootGames, 4000, 7000, out, elapsed, &multi, true, &dw, nullptr, order));
  assert(strEq(out.key, "2:777"));
  BoardStartup idle;
  idle.finishPoll(true, false, false);
  assert(!idle.canRotate());
  idle.finishPoll(false, false, false);
  assert(idle.stage == BoardStartup::Initial && !idle.canRotate());
  idle.finishPoll(true, false, false);
  idle.finishPoll(true, false, false);
  assert(idle.canRotate());  // Completed empty sweep permits the idle clock.

  // Explicit resetToStart jumps immediately to the top of a new leagueOrder.
  uint8_t cfbFirst[L_COUNT] = {L_CFB, L_NFL, L_CBB, L_WCBB, L_WNBA, L_MLB, L_NBA, L_NHL};
  std::vector<GameInfo> noFavs;
  noFavs.push_back(mk("0:601", L_NFL, GS_FINAL, false));
  noFavs.push_back(mk("1:602", L_CFB, GS_FINAL, false));
  RotationEngine rotOrder;
  assert(rotOrder.current(noFavs, 1000, 7000, out, elapsed, &multi, false, &dw, nullptr, order));
  assert(strEq(out.key, "0:601"));
  assert(rotOrder.current(noFavs, 2000, 7000, out, elapsed, &multi, false, &dw, nullptr, cfbFirst, true));
  assert(strEq(out.key, "1:602"));
  printf("[PASS] memory ceilings, league order permutation & favorite-first user-ordered rotation\n");
}

static void testRotationAcrossRefreshes() {
  std::vector<GameInfo> games(6);
  for (int i = 0; i < 6; ++i) {
    snprintf(games[i].key, sizeof(games[i].key), "0:%d", i + 1);
    games[i].state = GS_LIVE;
    games[i].priority = 10 - i;
  }
  GameInfo out;
  uint32_t elapsed;
  RotationEngine rot;
  auto show = [&](uint32_t now, const char* key, bool advance = false) {
    assert(rot.current(games, now, 7000, out, elapsed, nullptr, advance));
    assert(strEq(out.key, key));
  };
  show(1000, "0:1");
  show(8000, "0:2");
  games[1].priority = 11;  // Current game moved ahead of a previously shown card.
  std::reverse(games.begin(), games.end());
  show(11000, "0:2");
  assert(elapsed == 3000);
  show(15000, "0:3");
  games.erase(games.begin() + 3);  // Remove the current game.
  show(16000, "0:4");
  assert(elapsed == 0);
  show(23000, "0:5");
  show(30000, "0:6");
  show(37000, "0:2");  // The next pass uses the new priority order.

  // Outside the favorites group, a score can bring a marquee game forward
  // without replaying it before the remaining games get a turn.
  for (auto& game : games) game.isPrimetime = true;
  RotationEngine focus;
  assert(focus.current(games, 1000, 7000, out, elapsed) && strEq(out.key, "0:6"));
  games[2].lastScoreChangeMs = 8000;
  assert(focus.current(games, 8000, 7000, out, elapsed) && strEq(out.key, "0:4"));
  games[0].lastScoreChangeMs = 15000;
  assert(focus.current(games, 15000, 7000, out, elapsed) && strEq(out.key, "0:4"));
  assert(focus.current(games, 16000, 7000, out, elapsed, nullptr, true) && strEq(out.key, "0:2"));

  // A long halftime gives the entire active slate uninterrupted turns.
  RotationEngine halftime;
  int priority = 100;
  for (auto& game : games) {
    game.isPrimetime = false;
    game.priority = priority--;
  }
  games.front().isFavorite = true;
  games.front().state = GS_BREAK;
  const char* sequence[] = {"0:5", "0:4", "0:2", "0:1", "0:5", "0:4"};
  for (int i = 0; i < 6; ++i) {
    if (i == 3) std::swap(games[1], games[4]);  // A refresh during the checks.
    assert(halftime.current(games, 1000 + i * 1000, 7000, out, elapsed, nullptr, i > 0));
    assert(strEq(out.key, sequence[i]));
  }
  printf("[PASS] refreshed order, removals, featured score changes and halftime coverage\n");
}

static void testBalancedLiveFavorites() {
  auto replay = [](uint32_t base, uint32_t interval) {
    std::vector<GameInfo> games(2);
    games[0].league = L_CBB;
    games[1].league = L_NBA;
    games[0].isCrunchTime = games[0].isUpsetAlert = true;
    for (auto& g : games) {
      strcpy(g.key, g.league == L_CBB ? "2:1" : "6:2");
      g.state = GS_LIVE;
      g.isFavorite = true;
    }

    RotationEngine rotation;
    GameInfo card;
    uint32_t elapsed, dwell;
    bool multiple;
    for (uint32_t turn = 0; turn < 6; ++turn) {
      const uint32_t start = 1000 + turn * interval;
      auto show = [&](uint32_t offset) {
        assert(rotation.current(games, start + offset, base, card, elapsed, &multiple, false, &dwell));
        assert(multiple && strEq(card.key, turn % 2 ? "6:2" : "2:1"));
        assert(dwell == interval && elapsed == offset);
      };
      for (auto& g : games) {
        g.observedMs = start;
        // First neither clock is stopped, then one, then both. No confirmed timeout.
        g.inTimeout = turn >= 4 || (turn >= 2 && g.league == L_NBA);
      }
      show(0);
      std::reverse(games.begin(), games.end());
      for (auto& g : games) {
        if (g.league != L_CBB) continue;
        g.homeScore += 2;
        g.lastScoreChangeMs = start + 6000;  // Only one favorite keeps scoring.
      }
      show(6000);
      show(interval - 1);
    }
  };
  replay(7000, 21000);
  replay(3000, 18000);
  replay(30000, 30000);
  printf("[PASS] alternating full favorite turns across scores, soft timeouts and feed reordering\n");
}

static void testFavoriteIntermissions() {
  std::vector<GameInfo> games(6);
  for (int i = 0; i < (int)games.size(); ++i) {
    auto& g = games[i];
    snprintf(g.key, sizeof(g.key), "%d:42", i);
    g.league = (LeagueId)i;
    g.state = GS_LIVE;
    g.priority = 2000 - i;
  }
  auto& first = games[0];
  auto& second = games[1];
  first.isFavorite = second.isFavorite = true;
  second.period = 4;
  second.clockSec = 47;
  second.homeScore = 35; // Near the end, but not classified as a close finish.
  games[2].isPrimetime = true;
  games[3].period = 4;
  games[3].clockSec = 10;
  games[3].homeScore = 1; // Normally eligible for a late-game peek.
  games[5].state = GS_BREAK;
  strcpy(games[5].statusText, "END Q1");

  RotationEngine rotation;
  GameInfo card;
  uint32_t elapsed, dwell;
  bool multiple;
  auto show = [&](uint32_t at, int expected, bool advance = false, const char* pin = nullptr) {
    assert(rotation.current(games, at, 7000, card, elapsed, &multiple, advance, &dwell, pin));
    assert(strEq(card.key, games[expected].key));
  };
  show(1000, 0);
  first.state = GS_BREAK;
  first.isHalftime = true;
  strcpy(first.statusText, "HALF");
  show(1100, 1);
  assert(!multiple && elapsed == 0);
  first.lastScoreChangeMs = 9000; // Even a score correction must stay off screen.
  show(9100, 1);
  show(31000, 1);
  show(40000, 1, true);
  show(41000, 0, false, first.key); // Pinning a halftime score is still allowed.
  show(42000, 1);
  assert(!multiple && rotation.cycle.size() == 1);

  second.state = GS_FINAL;
  second.wentFinalMs = 43000;
  // Freshly finished favorite holds and flashes FINAL instead of bouncing away immediately.
  show(43000, 1);
  assert(!multiple && elapsed == 0 && dwell == FRESH_FINAL_HOLD_MS);
  show(57999, 1);
  // Once the fresh-final hold finishes, cycling covers the halftime favorite with all remaining
  // live and break games (including non-favorite END Q1).
  show(58000, 2);
  assert(multiple && rotation.cycle.size() == 4 && elapsed == 0);
  show(65000, 3);
  show(72000, 4);
  show(79000, 5);
  show(86000, 2); // Full cycling pass includes marquee, regular live, and non-favorite quarter break.
  first.state = GS_LIVE;
  first.isHalftime = false;
  first.period = 3;
  strcpy(first.statusText, "Q3 14:59");
  show(86100, 0);
  assert(elapsed == 0);
  show(86200, 0);

  // A quarter break also hands off, even with the other favorite in timeout.
  first.state = GS_BREAK;
  strcpy(first.statusText, "END Q3");
  second.state = GS_LIVE;
  second.inTimeout = true;
  show(87000, 1);
  assert(!multiple);
  second.state = GS_BREAK;
  show(88000, 3);  // The last break ended on game 2. Continue the unfinished pass.
  assert(rotation.cycle.size() == 4);
  second.state = GS_LIVE;
  show(89000, 1);
  assert(!multiple);
  printf("[PASS] active favorite, halftime and quarter breaks, fresh final hold, full live pass and resumption\n");
}

static void testConfirmedTimeoutRotation() {
  auto game = [](const char* key, LeagueId league, bool favorite, int priority) {
    GameInfo g;
    copyStr(g.key, sizeof(g.key), key);
    g.league = league;
    g.state = GS_LIVE;
    g.isFavorite = favorite;
    g.priority = priority;
    g.observedMs = 1000;
    return g;
  };
  GameInfo out;
  uint32_t elapsed = 0, dwell = 0;
  bool multiple = false;

  // A lone confirmed timeout may open a rotation, but falls back to its favorite
  // when no other fresh live score is available.
  std::vector<GameInfo> games = {game("2:fav", L_NBA, true, 100)};
  games[0].confirmedTimeout = true;
  RotationEngine solo;
  assert(solo.current(games, 2000, 7000, out, elapsed, &multiple, false, &dwell));
  assert(strEq(out.key, "2:fav") && !multiple);
  games.push_back(game("0:other", L_NFL, false, 90));
  assert(solo.current(games, 3000, 7000, out, elapsed, &multiple, false, &dwell));
  assert(strEq(out.key, "0:other") && !multiple && dwell == 7000);

  // A playing favorite keeps the normal favorite-only rotation while its peer
  // is stopped; a halftime favorite is also omitted from timeout alternatives.
  games = {game("2:stopped", L_NBA, true, 100), game("3:playing", L_WCBB, true, 90),
           game("1:half", L_CFB, true, 80), game("0:other", L_NFL, false, 70)};
  games[0].confirmedTimeout = true;
  games[2].state = GS_BREAK;
  RotationEngine favoritePeer;
  assert(favoritePeer.current(games, 2000, 7000, out, elapsed, &multiple, false, &dwell));
  assert(strEq(out.key, "3:playing") && !multiple && favoritePeer.cycle.size() == 1);

  // With all favorites stopped, intermissions and confirmed timeouts are skipped
  // and ordinary live games use the configured dwell and Next selection.
  games = {game("2:timeout", L_NBA, true, 100), game("3:half", L_WCBB, true, 90),
           game("0:first", L_NFL, false, 80), game("1:second", L_CFB, false, 70)};
  games[0].confirmedTimeout = true;
  games[1].state = GS_BREAK;
  games[2].isCrunchTime = true;
  RotationEngine allStopped;
  assert(allStopped.current(games, 2000, 7000, out, elapsed, &multiple, false, &dwell));
  assert(strEq(out.key, "0:first") && multiple && dwell == 7000);
  assert(allStopped.current(games, 3000, 7000, out, elapsed, &multiple, true, &dwell));
  assert(strEq(out.key, "1:second") && dwell == 7000);
  games[1].state = GS_LIVE;
  games[1].confirmedTimeout = true;
  assert(allStopped.current(games, 3500, 7000, out, elapsed, &multiple, false, &dwell));
  assert(strEq(out.key, "1:second") && elapsed == 500 && allStopped.cycle.size() == 2);

  // Pins retain precedence. A resumed favorite interrupts an alternative turn
  // immediately and receives a fresh slot; soft inTimeout alone never hands off.
  assert(allStopped.current(games, 4000, 7000, out, elapsed, &multiple, false, &dwell, "3:half"));
  assert(strEq(out.key, "3:half") && !multiple);
  games[0].confirmedTimeout = false;
  assert(allStopped.current(games, 5000, 7000, out, elapsed, &multiple, false, &dwell));
  assert(strEq(out.key, "2:timeout") && elapsed == 0 && !multiple);
  games[0].confirmedTimeout = true;
  games[0].inTimeout = true;
  RotationEngine softOnly;
  assert(softOnly.current(games, 6000, 7000, out, elapsed, &multiple, false, &dwell));
  assert(strEq(out.key, "0:first"));
  games[0].confirmedTimeout = false;
  assert(softOnly.current(games, 7000, 7000, out, elapsed, &multiple, false, &dwell));
  assert(strEq(out.key, "2:timeout") && !multiple);

  // Timeout score updates get the full 3000ms visible flash before handoff.
  games = {game("2:flash", L_WCBB, true, 100), game("0:alt", L_NFL, false, 90)};
  RotationEngine flash;
  assert(flash.current(games, 1000, 7000, out, elapsed));
  games[0].confirmedTimeout = true;
  games[0].lastScoreChangeMs = 2000;
  assert(flash.current(games, 2500, 7000, out, elapsed, &multiple, false, &dwell));
  assert(strEq(out.key, "2:flash"));
  assert(flash.current(games, 5000, 7000, out, elapsed, &multiple, false, &dwell));
  assert(strEq(out.key, "0:alt"));

  // Alternatives must have a fresh, released sample and must not be syncing.
  games = {game("2:freshFav", L_NBA, true, 100), game("0:fresh", L_NFL, false, 90),
           game("1:sync", L_CFB, false, 80), game("3:stale", L_WCBB, false, 70)};
  games[0].confirmedTimeout = true;
  games[0].observedMs = games[1].observedMs = games[2].observedMs = 199900;
  games[2].syncing = true;
  games[3].observedMs = 1;
  RotationEngine freshness;
  assert(freshness.current(games, 200000, 7000, out, elapsed, &multiple, false, &dwell));
  assert(strEq(out.key, "0:fresh") && freshness.cycle.size() == 1);
  games.erase(games.begin() + 1);
  assert(freshness.current(games, 200010, 7000, out, elapsed) && strEq(out.key, "2:freshFav"));
  printf("[PASS] confirmed timeout rotation, dwell, return, score flash, pin and freshness\n");
}

static void testFullBoardPass() {
  RotationEngine rot;
  std::vector<GameInfo> games(HARD_MAX_BOARD_GAMES);
  auto setGame = [](GameInfo& game, int id) {
    snprintf(game.key, sizeof(game.key), "0:%d", id);
    game.state = GS_LIVE;
  };
  for (int i = 0; i < HARD_MAX_BOARD_GAMES; ++i) setGame(games[i], i);
  bool visited[HARD_MAX_BOARD_GAMES + 2] = {};
  for (int step = 0; step < HARD_MAX_BOARD_GAMES + 2; ++step) {
    // Replace two earlier cards mid-pass and reshuffle every tick.
    if (step == 10) {
      int id = HARD_MAX_BOARD_GAMES;
      for (auto& game : games) {
        if (visited[atoi(game.key + 2)]) setGame(game, id++);
        if (id == HARD_MAX_BOARD_GAMES + 2) break;
      }
    }
    std::rotate(games.begin(), games.begin() + 7, games.end());
    for (int i = 0; i < HARD_MAX_BOARD_GAMES; ++i) games[i].priority = (step * 23 + i * 17) % HARD_MAX_BOARD_GAMES;
    GameInfo out;
    uint32_t elapsed = 0;
    assert(rot.current(games, 0xfffff000u + step * 7000u, 7000, out, elapsed));
    int id = atoi(out.key + 2);
    assert(!visited[id]);
    visited[id] = true;
  }
  printf("[PASS] full 52-game board, replacements, priority changes and timer wrap\n");
}

static void testLiveOnlyTransitions() {
  const time_t today = 1797091200;
  assert(!startDueForLivePoll(0, today));
  assert(!startDueForLivePoll(today + 901, today));
  assert(startDueForLivePoll(today + 900, today));
  assert(startDueForLivePoll(today - 60, today));
  std::vector<GameInfo> games(6);
  for (int i = 0; i < 6; ++i) {
    auto& g = games[i];
    snprintf(g.key, sizeof(g.key), "0:%d", i);
    g.startEpoch = today + i * 60;
    g.state = GS_PRE;
  }
  RotationEngine rot;
  GameInfo out;
  uint32_t elapsed, dwell;
  bool multiple;
  auto display = [&](uint32_t ms, const char* expected, const char* pin = nullptr) {
    assert(rot.current(games, ms, 10000, out, elapsed, &multiple, false,
                       &dwell, pin, nullptr, false, today));
    assert(strEq(out.key, expected));
    if (!pin && out.state == GS_LIVE) {
      for (const auto& slot : rot.cycle) {
        auto state = games[slot.idx].state;
        assert(state == GS_LIVE || state == GS_BREAK);
      }
    }
  };
  display(1000, "0:0");
  display(11000, "0:1");
  games[1].state = GS_LIVE;  // Same key, new live pass and timer.
  display(18000, "0:1");
  assert(!multiple && elapsed == 0);
  games[0].state = GS_LIVE;  // Seen in the schedule, still eligible for a live turn (2-game dwell = 30s).
  display(47999, "0:1");
  assert(multiple && elapsed == 29999 && dwell == 30000);
  display(48000, "0:0");
  games[0].isFavorite = true;
  games[0].state = GS_FINAL;
  games[0].wentFinalMs = 49000;
  // Freshly finished favorite flashes FINAL for its hold before moving to the remaining live game.
  display(49000, "0:0");
  assert(!multiple && elapsed == 0 && dwell == FRESH_FINAL_HOLD_MS);
  display(64000, "0:1");
  assert(!multiple && elapsed == 0);
  games[1].isFavorite = true;
  games[1].state = GS_BREAK;
  games[2].state = GS_FINAL;
  display(65000, "0:1");
  assert(multiple && rot.cycle.size() == 6);  // Halftime, today's two finals and three starts.
  display(66000, "0:2", "0:2");
  display(67000, "0:3", "0:3");
  display(68000, "0:1");
  games[1].state = GS_FINAL;
  games[1].wentFinalMs = 69000;
  display(69000, "0:1");      // Freshly finished lone favorite holds for 45s.
  assert(!multiple && dwell == 45000UL);
  games[4].state = GS_LIVE;
  display(70000, "0:1");      // Still within the 15s fresh-final flash window.
  display(84000, "0:4");      // Once the 15s flash finishes, the new live game takes over immediately.
  assert(!multiple && elapsed == 0);
  printf("[PASS] first start, new live arrivals, final flash handoff, halftime, pins and idle recovery\n");
}

static time_t localTimeAt(int year, int month, int date, int hour, int minute = 0) {
  tm local = {};
  local.tm_year = year - 1900;
  local.tm_mon = month - 1;
  local.tm_mday = date;
  local.tm_hour = hour;
  local.tm_min = minute;
  local.tm_isdst = -1;
  return mktime(&local);
}

static GameInfo recapGame(const char* key, LeagueId league, GameState state, time_t start) {
  GameInfo g;
  copyStr(g.key, sizeof(g.key), key);
  g.league = league;
  g.state = state;
  g.startEpoch = start;
  g.observedMs = 1000;
  return g;
}

static void testHalftimeRecap() {
  const time_t night = localTimeAt(2027, 1, 1, 23, 59) + 50;
  ScoreboardDay day;
  day.update(night);
  auto today = [&](time_t t) { return day.contains(t); };
  for (uint32_t interval : {3000U, 7000U, 30000U}) {
    for (bool favorite : {false, true}) {
      RotationEngine rotation;
      auto bos = recapGame("BOS-UTA", L_NBA, GS_LIVE, night - 3600);
      bos.isFavorite = favorite;
      std::vector<GameInfo> games{bos};
      for (int i = 1; i <= 8; ++i) {
        char key[8];
        snprintf(key, sizeof(key), "F%d", i);
        games.push_back(recapGame(key, L_NBA, GS_FINAL, night - 3600 - 900 * i));
      }
      games.push_back(recapGame("old", L_NHL, GS_FINAL, night - 86400));
      games.push_back(recapGame("future", L_NFL, GS_PRE, night + 86400));
      games.push_back(recapGame("mid", L_CBB, GS_FINAL, night - 7200));
      games.push_back(recapGame("unknown", L_NBA, GS_FINAL, 0));
      assert(applyLiveSlateFilter(games, 1000, nullptr, today));
      assert(games.size() == 9 && loneIntermission(games) == -1);
      GameInfo out;
      const uint32_t first = UINT32_MAX - 9000;
      uint32_t elapsed, dwell, now = first;
      bool multiple;
      auto show = [&](const char* key, uint32_t age = 0) {
        games[0].observedMs = now;
        // Cross midnight and the millisecond counter rollover during the pass.
        const time_t wall = night + (now - first) / 1000;
        tm local = {};
        localtime_r(&wall, &local);
        assert(continuingEvening(games, day, local) == (local.tm_hour == 0));
        assert(rotation.current(games, now, interval, out, elapsed, &multiple, false,
                                &dwell, nullptr, nullptr, false, wall));
        assert(strEq(out.key, key) && elapsed == age);
        assert(multiple == (games[0].state == GS_BREAK));
        if (multiple) assert(dwell == interval && rotation.cycle.size() == 9);
      };
      show("BOS-UTA");
      games[0].state = GS_BREAK;
      games[0].isHalftime = true;
      strcpy(games[0].statusText, "HALF");
      assert(loneIntermission(games) == 0);
      now += 500;
      auto hold = [&](const char* key) {
        show(key);
        std::reverse(games.begin() + 1, games.end());
        now += interval - 1;
        show(key, interval - 1);
        ++now;
      };
      // At seven seconds per card all eight fit before the first check-in.
      // A slow 30-second setting retains the three-card minimum.
      hold("BOS-UTA");
      for (int i = 1; i <= 8; ++i) {
        if (interval == 30000 && (i == 4 || i == 7)) hold("BOS-UTA");
        char key[8];
        snprintf(key, sizeof(key), "F%d", i);
        hold(key);
      }
      hold("BOS-UTA");
      hold("F1");
      games[0].state = GS_LIVE;
      games[0].isHalftime = false;
      strcpy(games[0].statusText, "Q3 11:59");
      show("BOS-UTA");
      assert(strEq(out.statusText, "Q3 11:59") && rotation.cycle.size() == 1);
      games[0].state = GS_BREAK;
      strcpy(games[0].statusText, "END Q3");
      now += 500;
      show("BOS-UTA");
      now += interval;
      show("F2");  // The prior quarter ended on F1. No rewind.
    }
  }
  printf("[PASS] Celtics-Jazz halftime, longer runs of finals, timers, refreshes and restart\n");
}

static void testRecapContinuity() {
  const time_t night = localTimeAt(2027, 1, 1, 19);
  std::vector<GameInfo> games{
    recapGame("HALF", L_NBA, GS_BREAK, night - 1800),
    recapGame("fav", L_NFL, GS_FINAL, night - 10800),
    recapGame("nhl", L_NHL, GS_FINAL, night - 3600),
    recapGame("nba", L_NBA, GS_FINAL, night - 7200),
    recapGame("nfl", L_NFL, GS_FINAL, night - 7200),
    recapGame("next", L_NBA, GS_PRE, night + 1800),
    recapGame("late", L_NBA, GS_PRE, night - 1800),
    recapGame("sync", L_NHL, GS_LIVE, night),
    recapGame("pending", L_NHL, GS_FINAL, night),
  };
  games[0].isFavorite = games[1].isFavorite = games[5].isFavorite = true;
  games[7].syncing = true;
  games[8].finalPending = true;
  uint8_t order[L_COUNT] = {L_NHL, L_NBA, L_NFL, L_CFB, L_CBB, L_WCBB, L_WNBA, L_MLB, L_PGA};
  GameInfo out;
  uint32_t elapsed, dwell;
  bool multiple;
  RotationEngine rotation;
  auto show = [&](uint32_t now, const char* key, bool next = false, const char* pin = nullptr) {
    assert(rotation.current(games, now, 7000, out, elapsed, &multiple, next, &dwell, pin, order, false, night));
    assert(strEq(out.key, key));
  };
  show(1000, "HALF");
  assert(rotation.cycle.size() == 6);
  show(2000, "fav", true);
  show(3000, "nhl", true);
  show(3100, "HALF", false, "HALF");
  assert(!multiple);
  show(13000, "HALF", false, "HALF");
  show(14000, "HALF");
  show(15000, "nba", true);
  // An ordinary game starts during halftime. Its live cycle may wrap
  // several times, but it cannot restart the list of completed scores.
  games[7].syncing = false;
  show(15100, "sync");
  assert(elapsed == 0 && rotation.cycle.size() == 2);
  show(22100, "next");
  show(29100, "sync");
  games[7].state = GS_BREAK;
  show(29200, "HALF");
  show(36200, "sync");
  show(43200, "nfl");
  games[7].state = GS_LIVE;
  show(43201, "sync");
  assert(elapsed == 0);
  games[0].state = GS_LIVE;
  show(43300, "HALF");
  assert(out.state == GS_LIVE && !multiple && elapsed == 0);

  // A sweep can insert a new favorite result before the current score.
  // Finish the available finals before switching to a later start.
  games = {recapGame("B", L_NBA, GS_BREAK, night - 1800),
           recapGame("score", L_NBA, GS_FINAL, night - 3600),
           recapGame("start", L_NBA, GS_PRE, night + 3600)};
  show(44000, "B");
  show(51000, "score");
  games.push_back(recapGame("added", L_NHL, GS_FINAL, night - 7200));
  games.back().isFavorite = true;
  show(58000, "added");
  show(65000, "start");
  printf("[PASS] recap priority, pins, Next, pending updates, multiple breaks and mid-slot handoffs\n");
}

static void testRecapPassesAcrossRefreshes() {
  const time_t wall = localTimeAt(2027, 1, 1, 22);
  for (int batch : {3, 8, 20})
  for (int breaks : {1, 2, 6}) {
    const uint32_t interval = batch == 8 ? 7000 : 3000;
    for (int n = 1; n <= HARD_MAX_BOARD_GAMES - breaks; ++n) {
      RotationEngine rotation;
      std::vector<GameInfo> games;
      for (int i = 0; i < n + breaks; ++i) {
        auto g = recapGame("", L_NBA, i < breaks ? GS_BREAK : GS_FINAL, wall - 7200);
        g.isHalftime = i < breaks && batch != 3;
        snprintf(g.key, sizeof(g.key), "%c%d", i < breaks ? 'H' : 'F', i < breaks ? i : i - breaks);
        games.push_back(g);
      }
      uint32_t ms = UINT32_MAX - 9000;
      int turn = 0;
      auto advance = [&]() {
        ms += interval;
        std::rotate(games.begin(), games.begin() + (turn * 13) % games.size(), games.end());
        for (auto& g : games) {
          g.observedMs = ms;
          const int id = atoi(g.key + 1);
          if (g.state == GS_FINAL) g.priority = (id * 17 + turn * 11) % 53;
          else g.priority = turn % 2 ? id : -id;
        }
        GameInfo out;
        uint32_t elapsed, dwell;
        assert(rotation.current(games, ms, interval, out, elapsed, nullptr, turn % 2 != 0,
                                &dwell, nullptr, nullptr, false, wall));
        assert(!elapsed && dwell == interval && rotation.cycle.size() == games.size());
        ++turn;
        return out;
      };
      int last[HARD_MAX_BOARD_GAMES] = {};
      for (int pass = 0; pass < 4; ++pass) {
        bool seen[HARD_MAX_BOARD_GAMES] = {};
        for (int i = 0; i < n; ++i) {
          if (i % batch == 0) {
            // Let play resume on the last result, then start another break.
            // This also interrupts an unfinished pass after each group.
            if (pass == 2) {
              auto& live = *std::find_if(games.begin(), games.end(), [](const GameInfo& g) {
                return strEq(g.key, "H0");
              });
              live.state = GS_LIVE;
              live.observedMs = ++ms;
              GameInfo out;
              uint32_t elapsed;
              assert(rotation.current(games, ms, interval, out, elapsed, nullptr, false,
                                      nullptr, nullptr, nullptr, false, wall));
              assert(out.state == GS_LIVE && !elapsed);
              live.state = GS_BREAK;
            }
            bool checked[HARD_MAX_BOARD_GAMES] = {};
            for (int j = 0; j < breaks; ++j) {
              auto check = advance();
              const int id = atoi(check.key + 1);
              assert(check.state == GS_BREAK && id < breaks && !checked[id]);
              checked[id] = true;
            }
          }
          auto score = advance();
          int id = atoi(score.key + 1);
          assert(score.state == GS_FINAL && id < n && !seen[id]);
          seen[id] = true;
          int number = 1 + pass * n + i;
          assert(!last[id] || number - last[id] >= std::min(n, 2 * batch));
          last[id] = number;
        }
      }
    }
  }
  printf("[PASS] shuffled and interrupted passes at every slate size with one, two and six intermissions\n");
}

static void testRecapReservations() {
  const time_t wall = localTimeAt(2027, 1, 1, 21);
  ScoreboardDay day;
  day.update(wall);
  RecapHistory history;
  static_assert(sizeof(RecapHistory) <= 2416, "keep coverage keys within the static RAM budget");
  history.add("6:0000000000001");
  assert(history.contains("6:0000000000001") && !history.contains("6:1") && !history.contains("7:0000000000001"));
  history.restartPass();
  assert(!history.contains("6:0000000000001") && history.order("6:0000000000001") == 1);
  for (int i = 1; i <= RecapHistory::CAPACITY; ++i) {
    char key[18];
    snprintf(key, sizeof(key), "6:%d", i);
    history.add(key);
  }
  assert(!history.order("6:0000000000001") && history.order("6:1") == 1);
  history.add("6:1");
  assert(history.count == RecapHistory::CAPACITY && history.order("6:1") == history.count);
  history.clear();

  auto settings = defaultSettings();
  const RecapSelection recap{&history, day, "6:1"}, idle{nullptr, day, ""};
  auto score = recapGame("6:1", L_NBA, GS_FINAL, wall - 7200);
  auto half = recapGame("6:301", L_NBA, GS_BREAK, wall - 1800);
  auto fresh = recapGame("6:302", L_NBA, GS_FINAL, wall - 7200);
  auto pending = recapGame("6:303", L_NBA, GS_FINAL, wall - 3600);
  auto pin = recapGame("6:304", L_NBA, GS_PRE, wall + 3600);
  pending.finalPending = true;
  assert(!idle.needsRefill({score}) && !recap.eligible(pending) && !recap.eligible(pin));
  assert(!fastRecapRefill({half}, 3, pin.key, true) && !fastRecapRefill({half}, 4, nullptr, false));
  assert(fastRecapRefill({half}, 4, nullptr, true) && !fastRecapRefill({half}, 7, nullptr, true));
  auto resumed = half;
  resumed.state = GS_LIVE;
  assert(!fastRecapRefill({half, resumed}, 3, nullptr, true));

  auto reserved = [&](const GameInfo& g) {
    return retentionRank(g, pin.key, [&](const char* key) { return strEq(key, fresh.key); });
  };
  auto prefer = [&](const GameInfo& a, const GameInfo& b) {
    return recap.prefer(a, b, reserved, settings.gamePriority);
  };
  std::vector<GameInfo> slots;
  auto admit = [&](GameInfo g) {
    recap.rank(g);
    retainGame(slots, g, 12, recap.ordinaryLimit(g, 8, 12), settings.gamePriority, prefer);
  };
  admit(score);
  assert(!recap.needsRefill(slots));
  history.add(score.key);
  assert(recap.needsRefill(slots));
  admit(score);
  for (int i = 2; i <= 40; ++i) {
    auto other = score;
    snprintf(other.key, sizeof(other.key), "6:%d", i);
    other.priority = 1000 + i;
    admit(other);
  }
  // Lower-priority protected entries arriving late must all survive.
  for (auto& g : {half, fresh, pending, pin}) admit(g);
  std::sort(slots.begin(), slots.end(), prefer);
  assert(slots.size() == 12 && strEq(slots[0].key, pin.key) && strEq(slots[1].key, half.key));
  assert(reserved(slots[2]) == 1 && reserved(slots[3]) == 1 && strEq(slots[4].key, score.key));
  assert(recap.limitBoard(slots, MIN_GAMES) && slots.size() == MIN_GAMES);
  assert(strEq(slots[4].key, score.key));
  // A refresh cannot bring an old score back after its league is disabled.
  settings.leagueOn[L_NBA] = false;
  std::vector<GameInfo> incoming{half, fresh, slots[5]};
  recap.prepareForPublish(incoming, {score}, settings.leagueOn, reserved);
  assert(strEq(incoming.back().key, slots[5].key));
  settings.leagueOn[L_NBA] = true;
  recap.prepareForPublish(incoming, {score}, settings.leagueOn, reserved);
  assert(strEq(incoming[1].key, fresh.key) && strEq(incoming.back().key, score.key));
  printf("[PASS] compact result identities, refill conditions, current game, pin and fresh-final reservations\n");
}

// Exercise the handoff from a larger ESPN response through the existing
// league slots and board limit. Sweep completion can fall mid-card.
static void testHalftimeRefill() {
  const time_t wall = localTimeAt(2027, 1, 1, 22);
  ScoreboardDay day;
  day.update(wall);
  const auto reserved = [](const GameInfo& g) {
    return retentionRank(g, nullptr, [](const char*) { return false; });
  };
  auto replay = [&](int results, int leagues, int dwell, int limit, int favorites, int lag) {
    const LeagueId sports[] = {L_NBA, L_NHL, L_CBB, L_WCBB, L_CFB, L_WNBA};
    Settings settings = defaultSettings();
    RotationEngine rotation;
    GameInfo out;
    std::vector<GameInfo> feed[L_COUNT], cache[L_COUNT], board, incoming;
    int refreshed[L_COUNT] = {};
    int serial = 0;
    for (int l = 0; l < leagues; ++l) {
      settings.leagueOn[sports[l]] = true;
      cache[l].reserve(12);
      for (int i = l ? 1 : 0; i <= results; ++i) {
        auto g = recapGame("", sports[l], i ? GS_FINAL : GS_BREAK, wall - 3600 - 60 * i);
        snprintf(g.key, sizeof(g.key), "%d:%d", (int)sports[l], 401000000 + serial++);
        g.isHalftime = !i;
        g.isPowerConf = leagueInfo(g.league).college;
        g.isFavorite = l == 0 && i && i <= favorites;
        feed[l].push_back(g);
      }
    }
    const int total = results * leagues;
    std::vector<int> last(total + 1);
    int turns = 0, checks = 0, distinct = 0, lastTurn = 0;
    int pollAt = 0, publishAt = 0;
    bool moreResults = false;
    for (int t = 0; t < 15 * 60; ++t) {
      const uint32_t ms = 1000 + 1000 * t;
      const RecapSelection recap{rotation.showingRecap ? &rotation.coveragePass : nullptr, day, out.key};
      auto prefer = [&](const GameInfo& a, const GameInfo& b) {
        return recap.prefer(a, b, reserved, settings.gamePriority);
      };
      if (t == pollAt) {
        std::vector<const GameInfo*> pool;
        moreResults = false;
        for (int l = 0; l < leagues; ++l) {
          auto& source = feed[l];
          auto& slots = cache[l];
          const bool overflow = slots.size() < source.size();
          if (!t || !l || (overflow && recap.needsRefill(slots)) || t - refreshed[l] >= 90) {
            refreshed[l] = t;
            std::rotate(source.begin(), source.begin() + (t * 7) % source.size(), source.end());
            const auto* storage = slots.data();
            slots.clear();
            for (auto g : source) {
              g.priority = (atoi(g.key + 2) % 1000 * 11 + t * 7) % 53;
              recap.rank(g);
              retainGame(slots, g, 12, recap.ordinaryLimit(g, 8, 12), settings.gamePriority, prefer);
            }
            assert(storage == slots.data() && slots.size() <= 12);
            if (!t && !l && !favorites) assert(slots.size() == 9);  // Half and eight ordinary finals.
          }
          moreResults |= slots.size() < source.size();
          for (auto& g : slots) {
            recap.rank(g);
            if (pool.size() < HARD_MAX_KEPT_GAMES) pool.push_back(&g);
            else recap.replaceWeakest(pool, g, prefer);
          }
        }
        incoming.clear();
        for (const auto* g : pool) incoming.push_back(*g);
        publishAt = t ? t + lag : 0;
      }
      if (t == publishAt) {
        recap.prepareForPublish(incoming, board, settings.leagueOn, reserved);
        std::sort(incoming.begin(), incoming.end(), [&](const GameInfo& a, const GameInfo& b) {
          const int cmp = recap.compare(a, b, reserved);
          if (cmp) return cmp > 0;
          return a.league != b.league ? a.league < b.league : higherPriority(a, b);
        });
        assert(applyLiveSlateFilter(incoming, ms, nullptr, [&](time_t start) { return day.contains(start); }));
        moreResults |= recap.limitBoard(incoming, limit);
        board = incoming;
        assert(board.size() <= (size_t)(limit + std::min(favorites, MAX_FAVORITE_GAMES)));
        pollAt = t + (fastRecapRefill(board, dwell, nullptr, moreResults) ? 15 : 25);
      }
      for (auto& g : board) g.observedMs = ms;
      uint32_t elapsed;
      assert(rotation.current(board, ms, dwell * 1000, out, elapsed, nullptr, false, nullptr,
                              nullptr, nullptr, false, wall + t));
      if (elapsed) continue;
      assert(!t || t - lastTurn == dwell);
      lastTurn = t;
      if (out.state == GS_BREAK) {
        if (total == 14 && dwell == 7) assert(turns % 14 == (checks % 2 ? 8 : 0));
        ++checks;
        continue;
      }
      assert(out.state == GS_FINAL);
      const int id = atoi(out.key + 2) - 401000000;
      assert(id > 0 && id <= total);
      ++turns;
      if (!last[id]) ++distinct;
      else {
        assert(distinct == total);  // Exhaust the feed, even when only one slice fits.
        assert(turns - last[id] >= std::min(total, 60 / dwell));
      }
      last[id] = turns;
    }
    assert(distinct == std::min(turns, total));
    if (total >= 300) assert(turns == (dwell == 7 ? 114 : 285));
    for (auto& g : board) if (g.state == GS_BREAK) g.state = GS_LIVE;
    uint32_t elapsed;
    assert(rotation.current(board, 900001, dwell * 1000, out, elapsed, nullptr, false,
                            nullptr, nullptr, nullptr, false, wall + 900));
    assert(out.state == GS_LIVE && !elapsed);
  };
  replay(14, 1, 7, 32, 0, 0);
  replay(14, 1, 7, 10, 8, 8);
  replay(14, 1, 3, 10, 0, 8);
  replay(70, 2, 3, 10, 2, 4);
  replay(70, 6, 7, 32, 8, 8);
  replay(70, 6, 3, 32, 0, 8);
  replay(300, 1, 3, 32, 0, 0);
  printf("[PASS] 15-minute halftime refills, slow sweeps, league and board limits, and return to play\n");
}

static void testRecapWindowAndStorage() {
  ScoreboardDay day;
  for (const auto& date : {localTimeAt(2027, 1, 1, 0, 30), localTimeAt(2027, 3, 14, 4, 59),
                           localTimeAt(2027, 11, 7, 4, 59)}) {
    day.update(date);
    tm morning = {}, evening = {};
    localtime_r(&day.start, &evening);
    localtime_r(&day.end, &morning);
    assert(morning.tm_hour == 5 && evening.tm_hour == 5);
    assert(day.contains(date) && day.contains(day.start) && !day.contains(day.start - 1));
    assert(!day.contains(day.end) && day.contains(day.end - 1));
  }
  const time_t shortlyAfterMidnight = localTimeAt(2027, 1, 1, 0, 30);
  const time_t evening = localTimeAt(2026, 12, 31, 20);
  day.update(shortlyAfterMidnight);
  assert(day.contains(evening) && !day.contains(evening + 86400));
  auto half = recapGame("half", L_NBA, GS_BREAK, evening + 7200);
  auto result = recapGame("final", L_NBA, GS_FINAL, evening);
  auto tomorrow = recapGame("tomorrow", L_NFL, GS_PRE, evening + 86400);
  std::vector<GameInfo> board{half, result, tomorrow};
  tm local = {};
  localtime_r(&shortlyAfterMidnight, &local);
  assert(continuingEvening(board, day, local));
  assert(!continuingEvening({result, tomorrow}, day, local));
  assert(!continuingEvening({recapGame("new", L_NBA, GS_LIVE, shortlyAfterMidnight)}, day, local));
  assert(usesDailyTeamBoard(L_NBA) && usesDailyTeamBoard(L_NHL) && usesDailyTeamBoard(L_CBB));
  assert(!usesDailyTeamBoard(L_PGA) && !usesDailyTeamBoard(L_NFL) && !usesDailyTeamBoard(L_CFB));
  const auto today = [&](time_t t) { return day.contains(t); };
  assert(applyLiveSlateFilter(board, 1000, nullptr, today) && board.size() == 2);
  RotationEngine rotation;
  GameInfo out;
  uint32_t elapsed;
  auto show = [&](uint32_t now, time_t wall, const char* key) {
    assert(rotation.current(board, now, 7000, out, elapsed, nullptr, false, nullptr, nullptr, nullptr, false, wall));
    assert(strEq(out.key, key));
  };
  show(1000, shortlyAfterMidnight, "half");
  show(8000, shortlyAfterMidnight, "final");
  show(8001, localTimeAt(2027, 1, 1, 5), "half");
  assert(rotation.cycle.size() == 1);
  board[0].observedMs = 1;
  show(200000, shortlyAfterMidnight, "half");
  assert(scoresExpired(200000, out.observedMs, true) && rotation.cycle.size() == 1);

  // Six breaks still need recaps. One returning game restores live-only
  // storage, keeping the pin and a recent result ahead of older finals.
  board.clear();
  for (size_t i = 0; i < MIN_LIVE_FILL_GAMES; ++i) {
    board.push_back(half);
    snprintf(board.back().key, sizeof(board.back().key), "half%u", unsigned(i));
  }
  board.push_back(result);
  assert(!isFullLiveSlate(board) && loneIntermission(board) == -1);
  // A non-primary game below the backfill cutoff won't actually be on
  // screen. It cannot displace the recap for six paused primary games.
  auto overflow = board;
  auto mid = recapGame("overflow", L_CBB, GS_LIVE, evening);
  overflow.push_back(mid);
  assert(applyLiveSlateFilter(overflow, 1000, nullptr, today));
  assert(overflow.size() == board.size() && strEq(overflow.back().key, result.key));
  overflow = board;
  overflow.push_back(mid);
  assert(applyLiveSlateFilter(overflow, 1000, mid.key, today));
  assert(overflow.size() == board.size() && strEq(overflow.back().key, mid.key));
  assert(applyLiveSlateFilter(board, 1000, nullptr, today) && board.size() == MIN_LIVE_FILL_GAMES + 1);
  board.front().state = GS_LIVE;
  assert(isFullLiveSlate(board));
  auto recent = recapGame("recent", L_NHL, GS_FINAL, evening);
  recent.wentFinalMs = 1100;
  board.push_back(recent);
  board.push_back(tomorrow);
  assert(applyLiveSlateFilter(board, 1200, tomorrow.key, today));
  assert(board.size() == MIN_LIVE_FILL_GAMES + 2);
  assert(strEq(board[MIN_LIVE_FILL_GAMES].key, "recent") && strEq(board.back().key, "tomorrow"));

  // A full league cache may contain eight equally scored, earlier finals.
  // A low-priority in-flight result and pin must still make the cut.
  auto tracked = [&](const char* key) { return strEq(key, recent.key); };
  auto prefer = [&](const GameInfo& a, const GameInfo& b) {
    int ra = retentionRank(a, tomorrow.key, tracked), rb = retentionRank(b, tomorrow.key, tracked);
    return ra == rb ? higherPriority(a, b) : ra > rb;
  };
  board.clear();
  for (int i = 0; i < 12; ++i) {
    snprintf(result.key, sizeof(result.key), "result-%d", i);
    result.priority = 100 + i;
    retainGame(board, result, 9, 8, GamePriority(), prefer);
  }
  recent.wentFinalMs = 0;  // Still in the raw league response.
  for (const auto& g : {half, recent, tomorrow}) retainGame(board, g, 9, 8, GamePriority(), prefer);
  std::sort(board.begin(), board.end(), prefer);
  assert(board.size() == 9 && strEq(board[0].key, "tomorrow") && strEq(board[1].key, "half") &&
         strEq(board[2].key, "recent"));
  printf("[PASS] midnight and DST, stale scores, dense breaks, restart checks and bounded result storage\n");
}

static void testRecapFreshFinalAndTimeouts() {
  const time_t now = localTimeAt(2027, 1, 1, 20);
  auto game = recapGame("game", L_NBA, GS_BREAK, now - 3600);
  auto finished = recapGame("new", L_NHL, GS_FINAL, now - 7200);
  auto old = recapGame("old", L_NFL, GS_FINAL, now - 14400);
  finished.wentFinalMs = 1000;
  std::vector<GameInfo> games{game, finished, old};
  RotationEngine rotation;
  GameInfo out;
  uint32_t elapsed, dwell;
  auto show = [&](uint32_t t, const char* key, bool next = false) {
    assert(rotation.current(games, t, 7000, out, elapsed, nullptr, next, &dwell, nullptr, nullptr, false, now));
    assert(strEq(out.key, key));
  };
  show(1000, "new");
  assert(dwell == 10000 && out.wentFinalMs == 1000);
  show(10999, "new");
  show(11000, "game");
  show(18000, "old");
  show(25000, "game");
  show(32000, "new");  // Do not show "old" on both sides of the check-in.
  assert(dwell == 7000 && !out.wentFinalMs && games[1].wentFinalMs == 1000);
  show(39000, "old");
  games[0].state = GS_LIVE;
  games[0].inTimeout = true;
  games[0].isFavorite = true;
  show(39001, "game");
  assert(!elapsed && rotation.cycle.size() == 1);
  games[0].confirmedTimeout = true;
  show(40000, "game", true);
  assert(rotation.cycle.size() == 1);  // A short favorite timeout stays put.
  games[0].isFavorite = false;
  games[0].isPrimetime = true;
  games[0].lastScoreChangeMs = 41000;
  show(42000, "game");
  show(44000, "new");
  show(44001, "old", true);
  games[0].confirmedTimeout = false;
  show(44002, "game");
  assert(!elapsed);

  games[0].isPrimetime = games[0].inTimeout = false;
  games[0].state = GS_BREAK;
  games[1] = recapGame("different", L_NHL, GS_FINAL, now - 3600);
  games[1].wentFinalMs = 45000;
  show(45000, "different");
  assert(dwell == 10000);
  games[0].state = GS_LIVE;
  show(46000, "game");  // A released restart even interrupts a long FINAL hold.
  assert(elapsed == 0 && rotation.cycle.size() == 1);
  printf("[PASS] one flashing farewell, steady recaps, soft and confirmed timeouts and score protection\n");
}

static void testConfiguredRotationTime() {
  const time_t today = 1797091200;
  // Enough ordinary games to avoid the deliberate small-slate extension.
  // Check natural advances, including after a feed reorder, without Next.
  for (int seconds : {10, 3, 7, 30}) {
    const uint32_t duration = seconds * 1000UL;
    for (int daysAhead : {0, 1}) {
      std::vector<GameInfo> games(6);
      for (int i = 0; i < 6; ++i) {
        auto& g = games[i];
        snprintf(g.key, sizeof(g.key), "2:%d", i);
        g.league = L_CBB;
        g.state = GS_PRE;
        g.startEpoch = today + daysAhead * 86400 + i * 60;
      }
      RotationEngine rotation;
      GameInfo out;
      uint32_t elapsed, dwell;
      auto at = [&](uint32_t ms, const char* expected) {
        assert(rotation.current(games, 1000 + ms, duration, out, elapsed, nullptr,
                                false, &dwell, nullptr, nullptr, false, today));
        assert(strEq(out.key, expected));
        assert(dwell == duration && elapsed == ms % duration);
      };
      at(0, "2:0");
      std::reverse(games.begin(), games.end());
      at(duration * 2 / 3, "2:0");
      at(duration - 1, "2:0");
      at(duration, "2:1");
      at(duration * 2 - 1, "2:1");
      at(duration * 2, "2:2");
    }
  }
  printf("[PASS] upcoming games today and later use the configured rotation time across refreshes\n");
}

static void testTieredPrioritiesAndLiveRegimes() {
  time_t wallToday = 1797091200;  // 2026-12-12 16:00:00 UTC
  time_t futureDay = wallToday + 3 * 86400;
  uint8_t nflFirst[L_COUNT] = {L_NFL, L_CFB, L_CBB, L_WCBB, L_WNBA, L_MLB, L_NBA, L_NHL};

  auto mk = [](const char* key, LeagueId lg, GameState st, bool fav, bool pt, time_t ep, int prio = 0) {
    GameInfo g;
    copyStr(g.key, sizeof(g.key), key);
    g.league = lg;
    g.state = st;
    g.isFavorite = fav;
    g.isPrimetime = pt;
    g.isPowerConf = leagueInfo(lg).college;
    g.startEpoch = ep;
    g.priority = prio;
    return g;
  };

  // 1. Idle 4-tier date-aware order:
  // Even with NFL first in leagueOrder, Tuesday/today CBB comes BEFORE Sunday NFL!
  // Order must be: Fav Today -> Today CBB -> Future Fav -> Future NFL.
  std::vector<GameInfo> idleGames;
  idleGames.push_back(mk("0:sunNfl", L_NFL, GS_PRE, false, false, futureDay + 3600));
  idleGames.push_back(mk("2:todayCbb", L_CBB, GS_PRE, false, false, wallToday + 3600));
  idleGames.push_back(mk("1:futFav", L_CFB, GS_PRE, true, false, futureDay));
  idleGames.push_back(mk("3:todayFav", L_WCBB, GS_PRE, true, false, wallToday + 1800));
  RotationEngine rotIdle;
  GameInfo out;
  uint32_t el = 0, dw = 0;
  bool multi = false;
  const char* expectIdle[4] = {"3:todayFav", "2:todayCbb", "1:futFav", "0:sunNfl"};
  for (int i = 0; i < 4; i++) {
    assert(rotIdle.current(idleGames, 1000 + i * 8000, 7000, out, el, &multi, i > 0, &dw, nullptr, nflFirst, false, wallToday));
    assert(strEq(out.key, expectIdle[i]));
  }

  // Regular games in progress exclude all upcoming games, even favorites.
  std::vector<GameInfo> lightLive = idleGames;
  lightLive.push_back(mk("0:final", L_NFL, GS_FINAL, true, false, wallToday));
  lightLive.push_back(mk("2:final", L_CBB, GS_FINAL, false, false, wallToday));
  lightLive.push_back(mk("2:liveLow", L_CBB, GS_LIVE, false, false, wallToday, 1050));
  lightLive.push_back(mk("3:liveHigh", L_WCBB, GS_LIVE, false, false, wallToday, 1380));
  RotationEngine rotLight;
  const char* expectLight[2] = {"3:liveHigh", "2:liveLow"};
  for (int i = 0; i < 4; i++) {
    assert(rotLight.current(lightLive, 1000 + i * 30000, 10000, out, el, &multi, false, &dw, nullptr, nflFirst, false, wallToday));
    assert(strEq(out.key, expectLight[i % 2]) && multi && dw == 30000);
  }

  // Larger live slates obey the same rule, including manual Next.
  std::vector<GameInfo> heavyLive = lightLive;
  heavyLive.push_back(mk("0:live3", L_NFL, GS_LIVE, false, false, wallToday, 1200));
  heavyLive.push_back(mk("0:live4", L_NFL, GS_LIVE, false, false, wallToday, 1100));
  RotationEngine rotHeavy;
  const char* expectHeavy[4] = {"3:liveHigh", "0:live3", "0:live4", "2:liveLow"};
  for (int i = 0; i < 4; i++) {
    assert(rotHeavy.current(heavyLive, 1000 + i * 8000, 7000, out, el, &multi, i > 0, &dw, nullptr, nflFirst, false, wallToday));
    assert(strEq(out.key, expectHeavy[i]));
  }
  assert(rotHeavy.current(heavyLive, 50000, 7000, out, el, &multi, true, &dw, nullptr, nflFirst, false, wallToday));
  assert(strEq(out.key, "3:liveHigh"));

  // Even a ranked WBB thriller with a new score cannot interrupt a favorite.
  GamePriority rules;
  GameInfo favorite = mk("2:favLive", L_CBB, GS_LIVE, true, false, wallToday, 1700);
  GameInfo ranked = mk("3:ranked", L_WCBB, GS_LIVE, false, true, wallToday, 3000);
  ranked.awayRank = 2;
  ranked.homeRank = 6;
  ranked.period = 4;
  ranked.clockSec = 45;
  ranked.awayScore = 71;
  ranked.homeScore = 70;
  ranked.isCrunchTime = true;
  GameInfo night = mk("0:snf", L_NFL, GS_LIVE, false, true, wallToday + 9*3600, 1550);
  GameInfo playoff = mk("0:day", L_NFL, GS_LIVE, false, true, wallToday + 4*3600, 1600);
  strcpy(playoff.broadcast, "NBC");
  assert(isPrimetimeNfl(night) && !isPrimetimeNfl(playoff));
  assert(higherPriority(favorite, ranked));
  std::vector<GameInfo> mixed = {ranked, playoff, favorite, night};
  RotationEngine rotation;
  auto show = [&](uint32_t now, bool advance = false) {
    assert(rotation.current(mixed, now, 7000, out, el, &multi, advance, &dw, nullptr, nflFirst,
                            false, wallToday, false, rules));
    return out.key;
  };
  assert(strEq(show(1000), favorite.key) && !multi);
  mixed[0].lastScoreChangeMs = 7800;
  assert(strEq(show(8000), favorite.key) && !multi);
  assert(strEq(show(30000, true), favorite.key) && !multi);
  rules.shareNfl = true;
  assert(strEq(show(31000, true), night.key) && multi && dw == 21000);
  assert(strEq(show(32000, true), favorite.key) && dw == 21000);
  assert(rotation.cycle.size() == 2);
  mixed[2].observedMs = mixed[3].observedMs = 32000;
  mixed[3].confirmedTimeout = true;
  assert(strEq(show(32500, true), favorite.key) && !multi);
  mixed[3].confirmedTimeout = false;
  rules.boost[L_NFL] = false; // independent of the shared night-game option
  assert(strEq(show(33000, true), night.key));
  GameInfo halftime = mk("1:half", L_CFB, GS_BREAK, true, false, wallToday);
  mixed.push_back(halftime);
  assert(strEq(show(33100), favorite.key) && !multi);
  mixed[2].state = GS_FINAL;
  show(33200);
  assert(rotation.cycle.size() == 3); // night game, ranked WBB and daytime playoff
  mixed[2].state = GS_LIVE;
  assert(strEq(show(33300), favorite.key) && !multi);
  mixed.pop_back();
  rules.shareNfl = false;
  assert(strEq(show(34000), favorite.key) && !multi);
  mixed[2].state = GS_FINAL;
  assert(strEq(show(35000), ranked.key) && !multi);
  rules.boost[L_WCBB] = false;
  show(36000);
  assert(rotation.cycle.size() == 3 && dw == 14000);
  assert(RotationEngine::hasLiveImportant({ranked})); // OTA safety is independent
  mixed[0].isFavorite = true;
  assert(strEq(show(37000), ranked.key) && !multi);

  // With no favorites, enabled leagues still get a close-finish check.
  mixed = {playoff, ranked};
  rules.boost[L_NFL] = true;
  mixed[1].isPrimetime = false;
  assert(strEq(show(38000), playoff.key) && !multi);
  rules.boost[L_WCBB] = true;
  assert(strEq(show(39000, true), ranked.key) && multi && dw == 6000);
  mixed[0].isCrunchTime = true;
  assert(strEq(show(40000), playoff.key) && !multi);

  uint32_t d1 = 0;
  // 5. Previous-day finals clear once today's games start (both Favorite and non-favorite finals):
  time_t yestNight = wallToday - 16 * 3600;
  std::vector<GameInfo> prevFinGames;
  prevFinGames.push_back(mk("2:yestFavFin", L_CBB, GS_FINAL, true, false, yestNight));
  prevFinGames.push_back(mk("0:yestNflFin", L_NFL, GS_FINAL, false, true, yestNight));
  prevFinGames.push_back(mk("3:todayFavPre", L_WCBB, GS_PRE, true, false, wallToday + 3600));
  RotationEngine rotPrev;
  // Morning before today's games start -> previous-day Favorite final leads!
  assert(rotPrev.current(prevFinGames, 1000, 7000, out, el, &multi, false, &d1, nullptr, nflFirst, false, wallToday));
  assert(strEq(out.key, "2:yestFavFin"));
  // Once a live game starts today -> previous-day finals are cleared!
  prevFinGames.push_back(mk("2:todayLive", L_CBB, GS_LIVE, false, false, wallToday, 1200));
  RotationEngine rotStarted;
  assert(rotStarted.current(prevFinGames, 1000, 7000, out, el, &multi, false, &d1, nullptr, nflFirst, false, wallToday));
  assert(strEq(out.key, "2:todayLive"));
  assert(rotStarted.current(prevFinGames, 9000, 7000, out, el, &multi, true, &d1, nullptr, nflFirst, false, wallToday));
  assert(!multi && strEq(out.key, "2:todayLive"));
  prevFinGames.back().state = GS_FINAL;
  assert(rotStarted.current(prevFinGames, 17000, 7000, out, el, &multi, false, &d1, nullptr, nflFirst, false, wallToday));
  assert(multi && strEq(out.key, "3:todayFavPre"));
  assert(rotStarted.cycle.size() == 2);

  printf("[PASS] idle order, favorites, NFL opt-in, league boosts, close finishes and final clearing\n");
}

static void testTeamStripes() {
  auto uni = teamLedColors(L_CBB, "2460");
  auto iowa = teamLedColors(L_WCBB, "2294", "231f20", "fcd116");
  auto isu = teamLedColors(L_CFB, "66", "ae192d", "");
  assert(uni.primary == 0x500778 && uni.secondary == 0xFFB500);
  assert(iowa.primary == 0xFFCD00 && iowa.secondary == 0x282828);
  assert(isu.primary == 0xC8102E && isu.secondary == 0xF1BE48);

  FrameBuffer fb;
  DisplayRenderer renderer(fb);
  auto pixel = [&](int x, int y) -> uint32_t {
    const auto* rgb = fb.px[y][x];
    return (rgb[0] << 16) | (rgb[1] << 8) | rgb[2];
  };
  GameInfo g;
  g.league = L_CFB;
  strcpy(g.awayAbbr, "IOWA");
  strcpy(g.homeAbbr, "ISU");
  g.awayColor = iowa.primary; g.awaySecondary = iowa.secondary;
  g.homeColor = isu.primary; g.homeSecondary = isu.secondary;
  g.homeRank = 9;
  g.awayScore = 17; g.homeScore = 24;
  g.possessionSide = 1;
  for (auto state : {GS_PRE, GS_LIVE, GS_BREAK, GS_FINAL}) {
    g.state = state;
    renderer.drawGame(g, 10000, 2000);
    for (int y = 1; y <= 7; ++y) {
      for (int x = 0; x < 6; ++x) {
        assert(pixel(x,y) == (x < 2 ? 0xFFCD00 : x < 4 ? LED_TEAM_BLACK : 0));
        assert(pixel(x,y+10) == (x < 2 ? 0xC8102E : x < 4 ? 0xF1BE48 : 0));
      }
    }
    assert(pixel(6,1) != 0 && pixel(6,12) == 0x99A7BC);
    if (state == GS_LIVE) assert(pixel(48,4) == 0xFFCC22);
    if (state == GS_FINAL) assert(pixel(48,14) == 0x38EE7C);
  }
  g.state = GS_LIVE;
  g.lastScoreChangeMs = 950;
  for (int side : {1, 2}) {
    g.scoredSide = side;
    for (int now : {1000, 1240, 3950}) {  // Pulse on, off, and expired during an on phase.
      renderer.drawGame(g, now, 0);
      const bool awayPulse = side == 1 && now == 1000;
      const bool homePulse = side == 2 && now == 1000;
      assert((pixel(0,1) != iowa.primary) == awayPulse);
      assert((pixel(2,1) != iowa.secondary) == awayPulse);
      assert((pixel(0,11) != isu.primary) == homePulse);
      assert((pixel(2,11) != isu.secondary) == homePulse);
      if (awayPulse) assert(pixel(0,1) == DisplayRenderer::blend(iowa.primary, 0xFFF4B8, 0.65f));
    }
  }
  g.awayRank = 25; g.awayScore = 102;
  strcpy(g.awayAbbr, "GRANDV");
  renderer.drawGame(g, 10000, 0);
  for (int y = 1; y <= 7; ++y) assert(pixel(45,y) == 0);
  printf("[PASS] primary and secondary stripes, near-black, rank and score clearance, game states and flash\n");
}

static void testPrimaryLedColors() {
  for (auto league : {L_CFB, L_CBB, L_WCBB}) {
    auto ill = teamLedColors(league, "356");
    auto nd = teamLedColors(league, "87", "062340", "c99700");
    assert(ill.primary == 0xFF5F05 && ill.secondary == 0x1E4278);
    assert(nd.primary == 0x174278 && nd.secondary == 0xC99700);
    assert(TeamColors::lookup(league, "87")->primary == 0x0C2340);
  }
  // These values distinguish navy, teal, brown, forest green, garnet and purple.
  assert(teamLedColors(L_CBB, "57").primary == 0x003087);  // Florida
  assert(teamLedColors(L_CBB, "127").primary == 0x2C7865);  // Michigan State
  assert(teamLedColors(L_CFB, "52").primary == 0x782F40);  // Florida State
  assert(teamLedColors(L_NFL, "5").primary == 0x784700);  // Cleveland
  assert(teamLedColors(L_NFL, "9").primary == 0x46786B);  // Green Bay
  assert(teamLedColors(L_NFL, "21").primary == 0x006D78);  // Philadelphia
  assert(teamLedColors(L_NFL, "30").primary == 0x006778);  // Jacksonville
  assert(teamLedColors(L_NFL, "33").primary == 0x261878);  // Baltimore
  assert(teamLedColors(L_NFL, "34").primary == 0x0A5078);  // Houston
  assert(teamLedColors(L_NFL, "23").primary == 0xFFB612);  // Pittsburgh
  assert(teamLedColors(L_NFL, "13").primary == 0xA5ACAF);  // Las Vegas
  auto fever = teamLedColors(L_WNBA, "5", "002d62", "e03a3e");
  assert(fever.primary == 0xE03A3E && fever.secondary == 0x174278);
  assert(teamLedColors(L_WNBA, "131935").primary != teamLedColors(L_NFL, "5").primary);
  // Missing or malformed IDs must never alias a known team or invent a color.
  for (const char* id : {"", "87x", "-87", "4294967383", "999999"}) {
    auto c = teamLedColors(L_CFB, id, "000000", "ffb612");
    assert(c.primary == 0xFFB612 && c.secondary == LED_TEAM_BLACK);
    assert(teamLedColors(L_CFB, id, "FFCD00", "231F20").secondary == LED_TEAM_BLACK);
    assert(teamLedColors(L_CFB, id).primary == 0xD0D0D0);
    assert(teamLedColors(L_CFB, id, "FF5F05", "ff5f07").secondary == LED_TEAM_BLACK);
    assert(teamLedColors(L_CFB, id, "FF5F05", "badhex").secondary == LED_TEAM_BLACK);
    assert(teamLedColors(L_CFB, id, "", "C8102E").primary == 0xC8102E);
  }
  printf("[PASS] team IDs, brand colors, dark shades, near-black and feed fallbacks\n");
}

static void testOtaDownloadRetries() {
  assert(tlsBuffersFit(17408, 52000));
  assert(!tlsBuffersFit(17407, 120000));  // Free bytes can be fragmented.
  assert(!tlsBuffersFit(42000, 51999));
  using Step = OtaDownloadStep;
  auto run = [](std::initializer_list<Step> script, Step expected, size_t requests,
                std::vector<uint32_t> waits) {
    auto next = script.begin();
    std::vector<uint32_t> delays;
    const auto result = runOtaDownload([&]() {
      assert(next != script.end());
      return *next++;
    }, [&](uint32_t delayMs) {
      delays.push_back(delayMs);
    });
    assert(result == expected && size_t(next - script.begin()) == requests);
    assert(delays == waits);
  };
  run({Step::Redirect, Step::Installed}, Step::Installed, 2, {});
  run({Step::ConnectFailed, Step::Redirect, Step::ConnectFailed, Step::Installed},
      Step::Installed, 4, {750, 2000});
  run({Step::Redirect, Step::ConnectFailed, Step::ConnectFailed, Step::ConnectFailed},
      Step::ConnectFailed, 4, {750, 2000});
  run({Step::ConnectFailed, Step::Redirect, Step::ConnectFailed, Step::Redirect, Step::ConnectFailed},
      Step::ConnectFailed, 5, {750, 2000});
  run({Step::Redirect, Step::Redirect, Step::Redirect, Step::ConnectFailed, Step::Installed},
      Step::Installed, 5, {750});
  run({Step::Redirect, Step::Redirect, Step::Redirect, Step::Redirect}, Step::Redirect, 4, {});
  run({Step::Redirect, Step::Failed, Step::Installed}, Step::Failed, 2, {});
  run({Step::ConnectFailed, Step::Failed, Step::Installed}, Step::Failed, 2, {750});
  run({Step::Failed, Step::Installed}, Step::Failed, 1, {});
  printf("[PASS] bounded OTA retries across redirects, low memory and terminal failures\n");
}

static void testOtaTriggers() {
  for (bool powerOn : {false, true}) {
    for (bool checked : {false, true}) {
      auto check = otaTrigger(OtaRequest::Check, powerOn, checked);
      assert(requiresInstallChoice(check, "1.6.11", "1.6.11"));
      auto manual = otaTrigger(OtaRequest::Install, powerOn, checked);
      assert(requiresInstallChoice(manual, "", "1.6.11"));
      assert(requiresInstallChoice(manual, "1.6.11", "1.6.12"));
      assert(!requiresInstallChoice(manual, "1.6.11", "1.6.11"));
      assert(manual == OtaTrigger::Manual);
      assert(!deferForGame(manual, true));
      auto automatic = otaTrigger(OtaRequest::None, powerOn, checked);
      assert((automatic == OtaTrigger::PowerOn) == (powerOn && !checked));
      assert(deferForGame(automatic, true) == (!powerOn || checked));
      assert(!deferForGame(automatic, false));
    }
  }
  printf("[PASS] manual, power-on, recovery and background OTA rules\n");
}

static void testReleaseRules() {
  assert(!linkRecoveryDue(80000, 0, 10000, 0));
  assert(!linkRecoveryDue(80000, 70000, 10000, 0));
  assert(!linkRecoveryDue(80000, 10000, 70000, 0));
  assert(!linkRecoveryDue(80000, 10000, 10000, 60000));
  assert(linkRecoveryDue(80000, 10000, 10000, 0));
  assert(linkRecoveryDue(50000, UINT32_MAX - 100, UINT32_MAX - 200, 0));
  assert(!watchdogExpired(100000, 100001));
  assert(!watchdogExpired(10, UINT32_MAX - 5));
  assert(watchdogExpired(100000, 9999));
  assert(!watchdogExpired(100000, 10000));
  assert(!watchdogExpired(100000, 0));
  for (uint32_t now : {0U, 0x80000010U, 0xfffffffeU}) {
    assert(deadlineDue(now, now));
    assert(!deadlineDue(now, now + 5));
    assert(deadlineDue(now + 6, now + 5));
  }
  Settings s = defaultSettings();
  assert(hasEnabledLeague(s));
  for (auto& enabled : s.leagueOn) enabled = false;
  assert(!hasEnabledLeague(s));
  GameInfo a;
  a.state = GS_BREAK;
  a.period = 2;
  strcpy(a.statusText, "DELAY");
  GameInfo b = a;
  b.state = GS_LIVE;
  b.homeScore = 2;
  assert(!holdRegression(a, b));
  a = b;
  a.homeScore = 4;
  a.observedMs = b.observedMs = 100;
  assert(holdRegression(a, b));
  a.regressStrikes = 1;
  assert(holdRegression(a, b));
  ++b.observedMs;
  assert(!holdRegression(a, b));
  a.state = GS_FINAL;
  assert(holdRegression(a, b));
  static_assert(sizeof(a.homeId) >= 13 && sizeof(a.awayId) >= 13, "12 digit IDs");
  assert(shootout(5, 2, "Final"));
  assert(shootout(4, 2, "Final/SO"));
  assert(!shootout(5, 3, "Final/2OT"));
  std::vector<GameInfo> games(6);
  strcpy(games[5].key, "1:99");
  std::vector<int> indices = {0, 1, 2, 3, 4, 5};
  prioritizePin(indices, games, "1:99");
  assert((indices == std::vector<int>{5, 0, 1, 2}));
  tm local = {};
  local.tm_year = 126;
  local.tm_mon = 2;
  local.tm_mday = 8;
  local.tm_hour = 23;
  assert(adjacentDay(local, -1).tm_mday == 7);
  local.tm_mon = 10;
  local.tm_mday = 1;
  local.tm_hour = 0;
  assert(adjacentDay(local, 1).tm_mday == 2);
  local.tm_mon = 11;
  local.tm_mday = 31;
  assert(adjacentDay(local, 1).tm_year == 127);
  printf("[PASS] release timing, empty leagues, corrections, pin order, hockey and dates\n");
}

static void testFootballPlayClock() {
  int period = 0, clockSec = -1;
  // Captured WASH vs ASU payload: STATUS_HALFTIME, period 2, lastPlay secondsLeft 1684 -> Q3 13:04.
  assert(resolveFootballPlayClock(L_CFB, 2, true, 1684, period, clockSec));
  assert(period == 3 && clockSec == 784);
  // Boundary values across quarters and NFL.
  assert(resolveFootballPlayClock(L_CFB, 2, true, 1799, period, clockSec));
  assert(period == 3 && clockSec == 899);
  assert(resolveFootballPlayClock(L_CFB, 2, true, 1792, period, clockSec));
  assert(period == 3 && clockSec == 892);
  assert(resolveFootballPlayClock(L_CFB, 1, true, 2685, period, clockSec));
  assert(period == 2 && clockSec == 885);
  assert(resolveFootballPlayClock(L_CFB, 3, true, 895, period, clockSec));
  assert(period == 4 && clockSec == 895);
  assert(resolveFootballPlayClock(L_NFL, 2, true, 895, period, clockSec));
  assert(period == 4 && clockSec == 895);
  assert(resolveFootballPlayClock(L_CFB, 2, true, 900, period, clockSec));
  assert(period == 4 && clockSec == 900);
  assert(resolveFootballPlayClock(L_CFB, 3, true, 1, period, clockSec));
  assert(period == 4 && clockSec == 1);
  // Must stay on break when secondsLeft is missing, zero, at/before boundary, OT, non-break, or non-football.
  assert(!resolveFootballPlayClock(L_CFB, 2, true, 1800, period, clockSec));
  assert(!resolveFootballPlayClock(L_CFB, 2, true, 1801, period, clockSec));
  assert(!resolveFootballPlayClock(L_CFB, 2, true, 0, period, clockSec));
  assert(!resolveFootballPlayClock(L_CFB, 2, true, -1, period, clockSec));
  assert(!resolveFootballPlayClock(L_CFB, 4, true, 300, period, clockSec));
  assert(!resolveFootballPlayClock(L_CFB, 2, false, 1684, period, clockSec));
  assert(!resolveFootballPlayClock(L_CBB, 2, true, 1684, period, clockSec));
  assert(!resolveFootballPlayClock(L_NBA, 2, true, 1684, period, clockSec));
  assert(!resolveFootballPlayClock(L_NHL, 2, true, 1684, period, clockSec));
  assert(!resolveFootballPlayClock(L_MLB, 2, true, 1684, period, clockSec));

  // Verify regression guard protects Q3 13:04 against stale HALF or older Q3 edge snapshot.
  GameInfo cur;
  cur.league = L_CFB;
  cur.state = GS_LIVE;
  cur.period = 3;
  cur.clockSec = 784;
  cur.awayScore = 14;
  cur.homeScore = 31;
  cur.observedMs = 1000;
  GameInfo staleHalf = cur;
  staleHalf.state = GS_BREAK;
  staleHalf.period = 2;
  staleHalf.clockSec = 0;
  staleHalf.observedMs = 2000;
  strcpy(staleHalf.statusText, "HALF");
  assert(holdRegression(cur, staleHalf));
  GameInfo olderQ3 = cur;
  olderQ3.clockSec = 886;
  olderQ3.observedMs = 2000;
  assert(holdRegression(cur, olderQ3));
  printf("[PASS] football stale break recovery from lastPlay secondsLeft\n");
}

static void testBasketballZeroClock() {
  GameInfo zero;
  zero.league = L_WCBB;
  strcpy(zero.key, "3:401922068");
  zero.state = GS_LIVE;
  zero.period = 2;
  zero.clockSec = 0;
  strcpy(zero.clockText, "0:00");
  strcpy(zero.statusText, "Q2 0:00");
  strcpy(zero.lastPlayId, "401922068123741188");
  zero.awayScore = 38;
  zero.homeScore = 22;
  zero.lastClockChangeMs = 1000;
  zero.observedMs = 10000;
  auto normalize = [](const GameInfo& old, GameInfo next) {
    normalizeQuarterBreak(old, next);
    return next;
  };
  GameInfo next = zero;
  next.observedMs = 13000;
  for (LeagueId league : {L_WCBB, L_WNBA, L_NBA, L_CBB}) {
    GameInfo prev = zero, curr = next;
    prev.league = curr.league = league;
    const int last = league == L_CBB ? 2 : 4;
    for (int period = 1; period <= last + 1; ++period) {
      prev.period = curr.period = period;
      auto g = normalize(prev, curr);
      if (period >= last) {
        assert(g.state == GS_LIVE);
      } else {
        bool half = period == last / 2;
        assert(g.state == GS_BREAK && g.isHalftime == half && !g.inTimeout);
        assert(strEq(g.statusText, half ? "HALF" : period == 1 ? "END Q1" : "END Q3"));
        assert(g.period == period && g.awayScore == 38 && g.homeScore == 22);
        assert(strEq(g.lastPlayId, prev.lastPlayId));
      }
    }
  }
  for (LeagueId league : {L_NFL, L_CFB, L_NHL, L_MLB}) {
    GameInfo prev = zero, curr = next;
    prev.league = curr.league = league;
    assert(normalize(prev, curr).state == GS_LIVE);
  }

  // Duplicate, out-of-order, stale or incomplete data cannot confirm a horn.
  for (uint32_t t : {9000u, 10000u, 12999u, 170000u}) {
    GameInfo curr = next;
    curr.observedMs = t;
    assert(normalize(zero, curr).state == GS_LIVE);
  }
  GameInfo curr = next;
  strcpy(curr.clockText, "0.2");
  assert(normalize(zero, curr).state == GS_LIVE);
  curr = next;
  curr.clockSec = -1;
  assert(normalize(zero, curr).state == GS_LIVE);
  curr = next;
  ++curr.homeScore;
  assert(normalize(zero, curr).state == GS_LIVE);
  curr = next;
  strcpy(curr.lastPlayId, "401922068123741189");
  assert(normalize(zero, curr).state == GS_LIVE);
  curr = next;
  curr.period = 3;
  assert(normalize(zero, curr).state == GS_LIVE);
  curr = next;
  strcpy(curr.key, "3:999");
  assert(normalize(zero, curr).state == GS_LIVE);
  curr = next;
  curr.state = GS_BREAK;
  strcpy(curr.statusText, "DELAY");
  assert(strEq(normalize(zero, curr).statusText, "DELAY"));
  assert(normalize(curr, next).state == GS_LIVE);
  curr = next;
  curr.state = GS_FINAL;
  assert(normalize(zero, curr).state == GS_FINAL);

  GameInfo half = normalize(zero, next);
  curr = next;
  curr.observedMs += 3000;
  ++curr.awayScore;
  auto corrected = normalize(half, curr);
  assert(corrected.state == GS_BREAK && corrected.awayScore == 39);
  // A restored second uses the normal two-observation clock correction rule.
  curr = next;
  curr.clockSec = 1;
  strcpy(curr.clockText, "0:01");
  curr.observedMs = 16000;
  auto restored = normalize(half, curr);
  assert(restored.state == GS_LIVE && holdRegression(half, restored));
  half.regressStrikes = 1;
  half.observedMs = restored.observedMs;
  restored.observedMs += 3000;
  assert(!holdRegression(half, restored));

  GameInfo mens = zero;
  mens.league = L_CBB;
  mens.period = 1;
  curr = mens;
  curr.observedMs = 13000;
  GameInfo mensHalf = normalize(mens, curr);
  curr.period = 2;
  curr.clockSec = 1200;
  strcpy(curr.clockText, "20:00");
  assert(normalize(mensHalf, curr).isHalftime);
  curr.clockSec = 1199;
  assert(normalize(mensHalf, curr).state == GS_LIVE);

  zero.lastClockChangeMs = 0xfffff000u;
  zero.observedMs = zero.lastClockChangeMs + 9000;
  next.observedMs = zero.lastClockChangeMs + 12000;
  assert(normalize(zero, next).state == GS_BREAK);
  printf("[PASS] missing basketball intermissions, corrections, stale snapshots and timer wrap\n");
}

static void testQuarterBreaks() {
  // Iowa–Notre Dame (401874320): ESPN still said IN_PROGRESS at Q1 0:00
  // with "End of 1st" and an End Period play. Either signal is sufficient.
  GameInfo iowa;
  iowa.league = L_CFB;
  iowa.period = 1;
  iowa.clockSec = 0;
  assert(isZeroClockIntermission(iowa, 4, false, true, "End of 1st"));
  assert(isZeroClockIntermission(iowa, 4, false, false, "End of 1st"));
  assert(isZeroClockIntermission(iowa, 4, false, true, "0:00 - 1st"));
  assert(!isZeroClockIntermission(iowa, 4, false, false, "0:00 - 1st"));
  assert(!isZeroClockIntermission(iowa, 4, true, true, "End of 1st"));
  iowa.clockSec = 1;
  assert(!isZeroClockIntermission(iowa, 4, false, true, "End of 1st"));
  iowa.clockSec = 0;
  iowa.period = 2;
  assert(isZeroClockIntermission(iowa, 4, false, false, "Halftime"));
  iowa.period = 4;
  assert(!isZeroClockIntermission(iowa, 4, false, true, "End of 4th"));

  for (LeagueId league : {L_NFL, L_CFB, L_NBA, L_WNBA, L_WCBB}) {
    int seconds = league == L_NBA ? 720 : (league == L_WNBA || league == L_WCBB) ? 600 : 900;
    for (int quarter = 1; quarter <= 3; ++quarter) {
      GameInfo before;
      before.league = league;
      snprintf(before.key, sizeof(before.key), "%d:123", int(league));
      before.state = GS_LIVE;
      before.period = quarter;
      before.clockSec = 4;
      GameInfo opening = before;
      opening.period++;
      opening.clockSec = seconds;
      opening.homeScore = 14;
      GameInfo shown = opening;
      normalizeQuarterBreak(before, shown);
      assert(shown.state == GS_BREAK && shown.period == quarter && shown.clockSec == 0);
      assert(shown.homeScore == 14 && shown.isHalftime == (quarter == 2));
      assert(strEq(shown.statusText, quarter == 1 ? "END Q1" : quarter == 2 ? "HALF" : "END Q3"));
      // Respect a real break even if the next feed only contains the new quarter.
      GameInfo repeated = opening;
      repeated.homeScore = 15;
      normalizeQuarterBreak(shown, repeated);
      assert(repeated.state == GS_BREAK && repeated.homeScore == 15 && strEq(repeated.statusText, shown.statusText));
      opening.clockSec--;
      normalizeQuarterBreak(shown, opening);
      assert(opening.state == GS_LIVE && !holdRegression(shown, opening));
    }
  }

  GameInfo old;
  old.state = GS_LIVE;
  old.period = 1;
  strcpy(old.key, "0:1");
  GameInfo opening = old;
  opening.period = 2;
  opening.clockSec = 900;
  GameInfo displayOnly = opening;
  displayOnly.clockSec = -1;
  strcpy(displayOnly.clockText, "15:00");
  normalizeQuarterBreak(old, displayOnly);
  assert(strEq(displayOnly.statusText, "END Q1"));
  auto unchanged = [](GameInfo prev, GameInfo next) {
    const GameState expected = next.state;
    normalizeQuarterBreak(prev, next);
    assert(next.state == expected);
  };
  for (LeagueId league : {L_CBB, L_NHL, L_MLB}) {
    GameInfo prev = old, next = opening;
    prev.league = next.league = league;
    unchanged(prev, next);
  }
  GameInfo prev = old;
  prev.state = GS_PRE;
  unchanged(prev, opening);
  prev = old;
  prev.syncing = true;
  unchanged(prev, opening);
  prev = old;
  strcpy(prev.key, "0:2");
  unchanged(prev, opening);
  prev = old;
  prev.period = 2;  // No prior quarter observed.
  unchanged(prev, opening);
  opening.state = GS_FINAL;
  unchanged(old, opening);
  opening.state = GS_LIVE;
  opening.period = 5;
  old.period = 4;
  unchanged(old, opening);

  // Play ID ordering & quarter-opening resumption rules.
  assert(newerPlayId("401874430188", "401874430192"));
  assert(newerPlayId("401873148998", "4018731481010"));
  assert(!newerPlayId("401874430188", "401874430188"));
  assert(!newerPlayId("401874430188", "401874430181"));
  assert(!newerPlayId("", "401874430192"));
  assert(!newerPlayId("0", "401874430192"));
  assert(newerPlayId("-90068151", "401874430192"));
  assert(!newerPlayId("401874430188", "-90068151"));

  // USC vs Ole Miss Q1->Q2: Play 1 (Rush at Q2 15:00) immediately exits END Q1.
  GameInfo endQ1;
  endQ1.league = L_CFB;
  strcpy(endQ1.key, "1:401874430");
  endQ1.state = GS_BREAK;
  endQ1.period = 1;
  endQ1.clockSec = 0;
  strcpy(endQ1.clockText, "0:00");
  strcpy(endQ1.statusText, "END Q1");
  strcpy(endQ1.lastPlayId, "401874430188");
  endQ1.timeoutPlay = TimeoutPlay::EndPeriod;

  // Same End Period play at Q2 15:00 stays END Q1.
  GameInfo sameEnd = endQ1;
  sameEnd.state = GS_LIVE;
  sameEnd.period = 2;
  sameEnd.clockSec = 900;
  strcpy(sameEnd.clockText, "15:00");
  strcpy(sameEnd.statusText, "Q2 15:00");
  normalizeQuarterBreak(endQ1, sameEnd);
  assert(sameEnd.state == GS_BREAK && strEq(sameEnd.statusText, "END Q1"));

  // Stale older Q1 play at Q2 15:00 stays END Q1 and preserves the EndPeriod marker/ID.
  GameInfo olderPlay = sameEnd;
  olderPlay.state = GS_LIVE;
  olderPlay.period = 2;
  olderPlay.clockSec = 900;
  strcpy(olderPlay.statusText, "Q2 15:00");
  strcpy(olderPlay.lastPlayId, "401874430181");
  olderPlay.timeoutPlay = TimeoutPlay::FirstDown;
  normalizeQuarterBreak(endQ1, olderPlay);
  assert(olderPlay.state == GS_BREAK && strEq(olderPlay.lastPlayId, "401874430188") &&
         olderPlay.timeoutPlay == TimeoutPlay::EndPeriod);

  // Intervening TV timeout at Q2 15:00 stays END Q1 and preserves EndPeriod status for lingering breaks.
  GameInfo breakTv = endQ1;
  breakTv.state = GS_LIVE;
  breakTv.period = 2;
  breakTv.clockSec = 900;
  strcpy(breakTv.statusText, "Q2 15:00");
  strcpy(breakTv.lastPlayId, "401874430189");
  breakTv.timeoutPlay = TimeoutPlay::TV;
  normalizeQuarterBreak(endQ1, breakTv);
  assert(breakTv.state == GS_BREAK && strEq(breakTv.lastPlayId, "401874430189") &&
         breakTv.timeoutPlay == TimeoutPlay::EndPeriod);

  // Play 1 of Q2 (Rush at Q2 15:00, newer play ID) resumes immediately!
  GameInfo play1 = endQ1;
  play1.state = GS_LIVE;
  play1.period = 2;
  play1.clockSec = 900;
  strcpy(play1.clockText, "15:00");
  strcpy(play1.statusText, "Q2 15:00");
  strcpy(play1.lastPlayId, "401874430192");
  play1.timeoutPlay = TimeoutPlay::FirstDown;
  normalizeQuarterBreak(breakTv, play1);
  assert(play1.state == GS_LIVE && play1.period == 2 && play1.clockSec == 900 && strEq(play1.statusText, "Q2 15:00"));

  // Lingering STATUS_END_PERIOD when Play 1 arrives after EndPeriod also promotes to Q2 15:00.
  GameInfo lingered = endQ1;
  strcpy(lingered.lastPlayId, "401874430192");
  lingered.timeoutPlay = TimeoutPlay::FirstDown;
  normalizeQuarterBreak(endQ1, lingered);
  assert(lingered.state == GS_LIVE && lingered.period == 2 && lingered.clockSec == 900 &&
         strEq(lingered.statusText, "Q2 15:00"));

  // Without EndPeriod seen yet, lingering STATUS_END_PERIOD must NOT exit on a non-kickoff play.
  GameInfo unendedBreak = endQ1;
  unendedBreak.timeoutPlay = TimeoutPlay::Other;
  GameInfo lateQ1 = unendedBreak;
  strcpy(lateQ1.lastPlayId, "401874430190");
  lateQ1.timeoutPlay = TimeoutPlay::Other;
  normalizeQuarterBreak(unendedBreak, lateQ1);
  assert(lateQ1.state == GS_BREAK && lateQ1.period == 1);

  // Q3 opening kickoff touchback (15:00) exits HALF even if no End of Half play existed.
  GameInfo halfBreak = endQ1;
  halfBreak.period = 2;
  halfBreak.isHalftime = true;
  strcpy(halfBreak.statusText, "HALF");
  strcpy(halfBreak.lastPlayId, "401874299383");
  halfBreak.timeoutPlay = TimeoutPlay::Other;
  GameInfo kickoff = halfBreak;
  kickoff.state = GS_LIVE;
  kickoff.period = 3;
  kickoff.clockSec = 900;
  strcpy(kickoff.clockText, "15:00");
  strcpy(kickoff.statusText, "Q3 15:00");
  kickoff.isHalftime = false;
  strcpy(kickoff.lastPlayId, "401874299395");
  kickoff.timeoutPlay = TimeoutPlay::Kickoff;
  normalizeQuarterBreak(halfBreak, kickoff);
  assert(kickoff.state == GS_LIVE && kickoff.period == 3 && kickoff.clockSec == 900);
  GameInfo lingeredKick = halfBreak;
  strcpy(lingeredKick.lastPlayId, "401874299395");
  lingeredKick.timeoutPlay = TimeoutPlay::Kickoff;
  normalizeQuarterBreak(halfBreak, lingeredKick);
  assert(lingeredKick.state == GS_LIVE && lingeredKick.period == 3 && strEq(lingeredKick.statusText, "Q3 15:00"));

  // Negative PAT ID at quarter end: permanent PAT ID or stale pre-PAT TD stays break; Q2 Rush resumes.
  GameInfo patBreak = endQ1;
  strcpy(patBreak.lastPlayId, "-90068151");
  patBreak.timeoutPlay = TimeoutPlay::Conversion;
  GameInfo patFinal = play1;
  patFinal.timeoutPlay = TimeoutPlay::Conversion;
  normalizeQuarterBreak(patBreak, patFinal);
  assert(patFinal.state == GS_BREAK);
  GameInfo staleTd = play1;
  staleTd.timeoutPlay = TimeoutPlay::Touchdown;
  normalizeQuarterBreak(patBreak, staleTd);
  assert(staleTd.state == GS_BREAK);
  // A touchdown on the first snap is distinct from the stale pre-PAT play
  // when the scoreboard also shows a new touchdown's worth of points.
  for (LeagueId league : {L_CFB, L_NFL}) {
    GameInfo afterPat = patBreak;
    afterPat.league = league;
    afterPat.homeScore = 7;
    GameInfo newTd = play1;
    newTd.league = league;
    newTd.timeoutPlay = TimeoutPlay::Touchdown;
    newTd.homeScore = afterPat.homeScore;
    newTd.awayScore = afterPat.awayScore + 6;
    normalizeQuarterBreak(afterPat, newTd);
    assert(newTd.state == GS_LIVE && newTd.period == 2 && newTd.clockSec == 900);
  }
  GameInfo q2Rush = play1;
  normalizeQuarterBreak(patBreak, q2Rush);
  assert(q2Rush.state == GS_LIVE && q2Rush.period == 2);

  // NBA / WCBB between-quarter substitutions at 12:00 / 10:00 must stay in break.
  for (LeagueId bball : {L_NBA, L_WCBB}) {
    GameInfo bbEnd;
    bbEnd.league = bball;
    strcpy(bbEnd.key, bball == L_NBA ? "6:1" : "3:1");
    bbEnd.state = GS_BREAK;
    bbEnd.period = 1;
    bbEnd.clockSec = 0;
    strcpy(bbEnd.statusText, "END Q1");
    strcpy(bbEnd.lastPlayId, "401910220182");
    bbEnd.timeoutPlay = TimeoutPlay::EndPeriod;
    GameInfo sub = bbEnd;
    sub.state = GS_LIVE;
    sub.period = 2;
    sub.clockSec = bball == L_NBA ? 720 : 600;
    strcpy(sub.statusText, bball == L_NBA ? "Q2 12:00" : "Q2 10:00");
    strcpy(sub.lastPlayId, "401910220194");
    sub.timeoutPlay = TimeoutPlay::Substitution;
    normalizeQuarterBreak(bbEnd, sub);
    assert(sub.state == GS_BREAK && strEq(sub.statusText, "END Q1"));
  }

  // Sweep deadline preservation: never push an already-overdue or earlier focus poll forward.
  assert(keepEarlierDeadline(0, 10000, 4000) == 14000);
  assert(keepEarlierDeadline(9500, 13500, 4000) == 9500);
  assert(keepEarlierDeadline(15000, 13500, 4000) == 15000);
  assert(keepEarlierDeadline(19000, 13500, 4000) == 17500);
  assert(keepEarlierDeadline(9500, 13500, 0) == 0);
  assert(keepEarlierDeadline(0xfffffff0U, 0xfffffff8U, 4000) == 0xfffffff0U);
  printf("[PASS] quarter opening clocks, halftime, corrections and live resumption\n");
}

static void testCfbMarqueeRule() {
  // Postseason single-ranked non-CFP bowl (e.g. #22 WASH vs ASU on ESPN at 8:40 PM EST): NOT marquee.
  assert(!isMarqueeCfb(true, false, true, true, true, false));
  // Postseason unranked non-CFP bowl: NOT marquee.
  assert(!isMarqueeCfb(true, false, false, true, true, false));
  // Postseason Top-25 vs Top-25 bowl: marquee (even without CFP note or national flag).
  assert(isMarqueeCfb(true, true, true, false, false, false));
  // Postseason CFP / Playoff / Championship game: marquee (even if unranked).
  assert(isMarqueeCfb(true, false, false, true, false, true));
  // Regular season behavior unchanged.
  assert(isMarqueeCfb(false, false, true, true, true, false));
  assert(!isMarqueeCfb(false, false, true, true, false, false));
  assert(isMarqueeCfb(false, true, true, true, false, false));
  assert(!isMarqueeCfb(false, true, true, false, false, false));
  printf("[PASS] CFB postseason marquee rule requires CFP/Playoff or Top-25 matchup\n");
}

static void testCyclingBreaksTimeoutsAndFreshFinals() {
  // 3 NBA, 2 NHL (one at END P2 break), 2 CBB (one at HALF, one in timeout) — all 7 must cycle.
  auto mk = [](const char* key, LeagueId lg, GameState st, const char* status, int prio) {
    GameInfo g;
    copyStr(g.key, sizeof(g.key), key);
    copyStr(g.statusText, sizeof(g.statusText), status);
    g.league = lg;
    g.state = st;
    g.priority = prio;
    g.observedMs = 1000;
    return g;
  };
  std::vector<GameInfo> slate = {
      mk("6:1", L_NBA, GS_LIVE, "Q4 3:59", 1150),
      mk("6:2", L_NBA, GS_LIVE, "Q4 7:37", 1140),
      mk("6:3", L_NBA, GS_LIVE, "Q3 10:40", 1130),
      mk("7:1", L_NHL, GS_LIVE, "P2 9:33", 1120),
      mk("7:2", L_NHL, GS_BREAK, "END P2", 1080),
      mk("2:1", L_CBB, GS_BREAK, "HALF", 1070),
      mk("2:2", L_CBB, GS_LIVE, "2H 11:28", 1060),
  };
  slate[5].isHalftime = true;
  slate[6].inTimeout = true;
  slate[6].confirmedTimeout = true;

  RotationEngine rot;
  GameInfo out;
  uint32_t el = 0, dw = 0;
  bool multi = false;
  const char* want[7] = {"6:1", "6:2", "6:3", "7:1", "7:2", "2:1", "2:2"};
  uint32_t t = 1000;
  for (int i = 0; i < 7; ++i) {
    assert(rot.current(slate, t, 7000, out, el, &multi, false, &dw));
    assert(multi && rot.cycle.size() == 7 && strEq(out.key, want[i]) && dw == 7000);
    t += 7000;
  }

  // Currently displayed game (2:2) becomes FINAL at t=48000 (right near end of its 7s slot):
  // it must NOT bounce away — it resets slotStart and holds for 10s flashing FINAL!
  slate[6].state = GS_FINAL;
  slate[6].wentFinalMs = 48000;
  strcpy(slate[6].statusText, "FINAL");
  assert(rot.current(slate, 48000, 7000, out, el, &multi, false, &dw));
  assert(strEq(out.key, "2:2") && el == 0 && dw == 10000);
  assert(rot.current(slate, 57999, 7000, out, el, &multi, false, &dw));
  assert(strEq(out.key, "2:2") && el == 9999);
  // After its 10s FINAL flash, it leaves live rotation cleanly (6 games remain).
  assert(rot.current(slate, 58000, 7000, out, el, &multi, false, &dw));
  assert(strEq(out.key, "6:1") && rot.cycle.size() == 6 && el == 0);

  // An off-screen game (7:2) becomes FINAL while 6:1 is on screen (even though 7:2 was seen earlier while live):
  // it must get its flashing FINAL turn and then leave live rotation.
  slate[4].state = GS_FINAL;
  slate[4].wentFinalMs = 60000;
  strcpy(slate[4].statusText, "FINAL");
  assert(rot.current(slate, 60000, 7000, out, el, &multi, false, &dw));
  assert(strEq(out.key, "6:1"));
  bool sawOffscreenFinal = false;
  uint32_t curT = 65000;
  for (int step = 0; step < 8; ++step) {
    assert(rot.current(slate, curT, 7000, out, el, &multi, false, &dw));
    if (strEq(out.key, "7:2")) {
      sawOffscreenFinal = true;
      assert(out.state == GS_FINAL && dw == 10000);
      curT += 10000;
      break;
    }
    curT += dw;
  }
  assert(sawOffscreenFinal);
  assert(rot.current(slate, curT, 7000, out, el, &multi, false, &dw));
  assert(!strEq(out.key, "7:2") && rot.cycle.size() == 5);

  // Verify DisplayRenderer flashes FINAL text, winner caret, and winner stripes for fresh finals.
  FrameBuffer fb;
  DisplayRenderer renderer(fb);
  auto pixel = [&](int x, int y) -> uint32_t {
    const auto* rgb = fb.px[y][x];
    return (rgb[0] << 16) | (rgb[1] << 8) | rgb[2];
  };
  GameInfo fin;
  fin.league = L_NBA;
  fin.state = GS_FINAL;
  strcpy(fin.awayAbbr, "PHI");
  strcpy(fin.homeAbbr, "PHX");
  strcpy(fin.statusText, "FINAL");
  fin.awayColor = 0x006BB6; fin.awaySecondary = 0xED174C;
  fin.homeColor = 0xE56020; fin.homeSecondary = 0x1D1160;
  fin.awayScore = 104; fin.homeScore = 112;
  fin.wentFinalMs = 1000;
  // Pulse on (now=1000 -> (1000/240)%2 == 0): bright green FINAL + flashing home stripes.
  renderer.drawGame(fin, 1000, 0);
  uint32_t finalOnPx = 0;
  for (int x = 1; x < 35; ++x)
    for (int y = 23; y < 30; ++y)
      if (pixel(x, y)) { finalOnPx = pixel(x, y); break; }
  assert(finalOnPx == 0x50FF90);
  assert(pixel(0, 11) == DisplayRenderer::blend(fin.homeColor, 0xFFF4B8, 0.65f));
  assert(pixel(0, 1) == fin.awayColor);
  // Pulse off (now=1240 -> (1240/240)%2 == 1): dim green FINAL + base home stripes.
  renderer.drawGame(fin, 1240, 240);
  uint32_t finalOffPx = 0;
  for (int x = 1; x < 35; ++x)
    for (int y = 23; y < 30; ++y)
      if (pixel(x, y)) { finalOffPx = pixel(x, y); break; }
  assert(finalOffPx == 0x144828);
  assert(pixel(0, 11) == fin.homeColor);
  // After FINAL_FLASH_MS: steady green FINAL (0x38EE7C).
  renderer.drawGame(fin, 1000 + FINAL_FLASH_MS + 1000, FINAL_FLASH_MS + 1000);
  uint32_t steadyPx = 0;
  for (int x = 1; x < 35; ++x)
    for (int y = 23; y < 30; ++y)
      if (pixel(x, y)) { steadyPx = pixel(x, y); break; }
  assert(steadyPx == 0x38EE7C);
  printf("[PASS] cycling breaks/timeouts, fresh final holds (on-screen & off-screen), and flashing FINAL render\n");
}

static void testLiveSlateStorageAndFastBoot() {
  GameInfo liveGame, breakGame, oldFinal, freshFinal, pendingFinal, upcoming, pinnedPre;
  strcpy(liveGame.key, "6:1"); liveGame.state = GS_LIVE;
  strcpy(breakGame.key, "7:2"); breakGame.state = GS_BREAK;
  strcpy(oldFinal.key, "2:3"); oldFinal.state = GS_FINAL; oldFinal.wentFinalMs = 0;
  strcpy(freshFinal.key, "6:4"); freshFinal.state = GS_FINAL; freshFinal.wentFinalMs = 50000;
  strcpy(pendingFinal.key, "2:5"); pendingFinal.state = GS_FINAL; pendingFinal.finalPending = true;
  strcpy(upcoming.key, "0:6"); upcoming.state = GS_PRE;
  strcpy(pinnedPre.key, "0:7"); pinnedPre.state = GS_PRE;

  assert(keepDuringLiveSlate(liveGame, 60000, "0:7"));
  assert(keepDuringLiveSlate(breakGame, 60000, "0:7"));
  assert(!keepDuringLiveSlate(oldFinal, 60000, "0:7"));
  assert(keepDuringLiveSlate(freshFinal, 60000, "0:7"));
  assert(!keepDuringLiveSlate(freshFinal, 50000 + FRESH_FINAL_KEEP_MS, "0:7"));
  assert(keepDuringLiveSlate(pendingFinal, 60000, "0:7"));
  assert(!keepDuringLiveSlate(upcoming, 60000, "0:7"));
  assert(keepDuringLiveSlate(pinnedPre, 60000, "0:7"));

  // Primary vs non-Power-4/5 college classification.
  GameInfo p5, midMajor, midNat, pro;
  p5.league = L_CBB; p5.isPowerConf = true;
  midMajor.league = L_CBB; midMajor.isPowerConf = false;
  midNat.league = L_CBB; midNat.isPowerConf = false;
  pro.league = L_NBA;
  assert(isPrimaryCollegeGame(p5, false));
  assert(!isPrimaryCollegeGame(midMajor, false));
  assert(isPrimaryCollegeGame(midNat, true));
  assert(isPrimaryCollegeGame(pro, false));

  // Fast boot when favorites are NOT playing: once favoritesChecked is set,
  // live and intermission team games can start immediately and Pass 1 can finish straight to Ready.
  BoardStartup boot;
  GameInfo nbaLive, nhlBreak, golfLive;
  nbaLive.league = L_NBA; nbaLive.state = GS_LIVE; nbaLive.observedMs = 2000; strcpy(nbaLive.eventId, "101");
  nhlBreak.league = L_NHL; nhlBreak.state = GS_BREAK; nhlBreak.observedMs = 2000; strcpy(nhlBreak.eventId, "102");
  golfLive.league = L_PGA; golfLive.state = GS_LIVE; golfLive.observedMs = 2000; strcpy(golfLive.eventId, "103");
  assert(!boot.canStartLive(nbaLive));
  assert(!boot.canStartLive(nhlBreak));
  boot.favoritesChecked = true;
  assert(boot.canStartLive(nbaLive));
  assert(boot.canStartLive(nhlBreak));
  assert(!boot.canStartLive(golfLive));
  boot.finishPoll(true, false, true, true);
  assert(boot.stage == BoardStartup::Ready && boot.canRotate() && boot.canShowIdle());

  // Progressive idle boot: once Pass 1 checks favorites + today's fast boards (idleReady=true),
  // idle games (or the idle clock on an empty day) display immediately while Pass 2 runs in background.
  BoardStartup idleBoot;
  GameInfo preGame;
  strcpy(preGame.key, "0:201");
  preGame.league = L_NFL;
  preGame.state = GS_PRE;
  std::vector<GameInfo> idleSlate = {preGame};
  idleBoot.finishPoll(true, false, true, false, true);
  assert(idleBoot.stage == BoardStartup::Discovering && !idleBoot.canRotate());
  assert(idleBoot.canShowIdle() && idleBoot.canDisplay(idleSlate, ""));
  RotationEngine idleRot;
  GameInfo out;
  uint32_t el = 0;
  assert(idleRot.current(idleSlate, 5000, 7000, out, el, nullptr, false, nullptr, nullptr, nullptr,
                         false, 0, !idleBoot.canShowIdle()));
  assert(strEq(out.key, "0:201"));
  idleBoot.finishPoll(true, false, true);
  assert(idleBoot.stage == BoardStartup::Ready && idleBoot.canRotate());

  BoardStartup emptyDay;
  emptyDay.finishPoll(true, false, false, false, true);
  assert(emptyDay.stage == BoardStartup::Discovering && emptyDay.canShowIdle());
  emptyDay.finishPoll(false, false, false);  // Transient Pass 2 error keeps the idle clock visible.
  assert(emptyDay.stage == BoardStartup::Fallback && emptyDay.canShowIdle());
  printf("[PASS] live-only board storage, non-Power-4/5 classification, and fast progressive boot\n");
}

static void testMidMajorLiveBackfillAndMixedRotation() {
  // ESPN+ must NOT count as a linear national broadcast, while linear TV networks still do.
  assert(!isNationalBroadcast("ESPN+"));
  assert(!isNationalBroadcast("espn+"));
  assert(!isNationalBroadcast(""));
  for (const char* net : {"ABC", "CBS", "NBC", "FOX", "ESPN", "ESPN2", "FS1", "TNT", "TBS", "CBSSN", "BTN"}) {
    assert(isNationalBroadcast(net));
  }

  auto mkGame = [](const char* key, LeagueId lg, GameState st, bool pwr, const char* bc,
                   int prio = 0, bool fav = false, time_t ep = 0) {
    GameInfo g;
    copyStr(g.key, sizeof(g.key), key);
    g.league = lg;
    g.state = st;
    g.isPowerConf = pwr;
    g.isFavorite = fav;
    g.priority = prio;
    g.startEpoch = ep;
    g.observedMs = 1000;
    copyStr(g.broadcast, sizeof(g.broadcast), bc);
    return g;
  };

  // Primary classification & candidate filtering: ESPN+ mid-majors are non-primary and
  // rejected when upcoming or old final, while live/break/fresh-final/pinned are allowed in scope 1.
  GameInfo midPre = mkGame("2:10", L_CBB, GS_PRE, false, "ESPN+", 0);
  GameInfo midOldFin = mkGame("2:11", L_CBB, GS_FINAL, false, "ESPN+", 0);
  GameInfo midLive = mkGame("2:12", L_CBB, GS_LIVE, false, "ESPN+", 570);
  GameInfo midBreak = mkGame("2:13", L_CBB, GS_BREAK, false, "ESPN+", 500);
  GameInfo midTvPre = mkGame("2:14", L_CBB, GS_PRE, false, "CBSSN", 50);
  GameInfo midFavPre = mkGame("2:15", L_CBB, GS_PRE, false, "ESPN+", 600, true);
  GameInfo midRankedPre = mkGame("2:16", L_CBB, GS_PRE, false, "ESPN+", 120);
  midRankedPre.homeRank = 18;
  GameInfo p5Pre = mkGame("2:17", L_CBB, GS_PRE, true, "ESPN+", 40);

  assert(!isPrimaryGame(midPre));
  assert(!isPrimaryGame(midLive));
  assert(isPrimaryGame(midTvPre));
  assert(isPrimaryGame(midFavPre));
  assert(isPrimaryGame(midRankedPre));
  assert(isPrimaryGame(p5Pre));

  assert(!keepCollegeCandidate(midPre, 1, false, false, false));
  assert(!keepCollegeCandidate(midOldFin, 1, false, false, false));
  assert(!keepCollegeCandidate(midPre, 0, false, false, false));
  assert(keepCollegeCandidate(midOldFin, 1, false, false, true));   // Fresh final transitioning out of live.
  assert(keepCollegeCandidate(midPre, 1, false, true, false));      // Manually pinned.
  assert(keepCollegeCandidate(midLive, 1, false, false, false));    // Live backfill candidate.
  assert(keepCollegeCandidate(midBreak, 1, false, false, false));   // Halftime/break backfill candidate.
  assert(!keepCollegeCandidate(midLive, 0, false, false, false));   // Top 25 + favs only excludes live mid-majors.
  assert(keepCollegeCandidate(midTvPre, 0, false, false, false));
  assert(keepCollegeCandidate(midFavPre, 0, true, false, false));
  assert(keepCollegeCandidate(midRankedPre, 0, false, false, false));
  assert(keepCollegeCandidate(p5Pre, 1, false, false, false));
  assert(!keepCollegeCandidate(p5Pre, 0, false, false, false));

  // Scenario 1: Idle slate (0 live) keeps only primary upcoming/finals, zero mid-majors.
  {
    std::vector<GameInfo> kept = {p5Pre, midPre, midOldFin, midTvPre};
    assert(!isFullLiveSlate(kept));
    assert(!applyLiveSlateFilter(kept, 50000));
    assert(kept.size() == 2 && strEq(kept[0].key, "2:17") && strEq(kept[1].key, "2:14"));
  }

  // Scenario 2: Sparse noon mid-majors (0 primary live, 2 live mid-majors) keep upcoming primary games too.
  {
    std::vector<GameInfo> kept = {midLive, midBreak, midFavPre, p5Pre, midPre};
    assert(!isFullLiveSlate(kept));
    assert(!applyLiveSlateFilter(kept, 50000));
    assert(kept.size() == 4);
    assert(strEq(kept[0].key, "2:12") && strEq(kept[1].key, "2:13") &&
           strEq(kept[2].key, "2:15") && strEq(kept[3].key, "2:17"));
  }

  // Scenario 3: 8 live mid-majors (0 primary live) fill the queue (>= MIN_LIVE_FILL_GAMES):
  // switches to full live slate, drops upcoming games, and keeps top 6 live mid-majors.
  {
    std::vector<GameInfo> kept;
    for (int i = 0; i < 8; ++i) {
      char k[12];
      snprintf(k, sizeof(k), "2:%d", 100 + i);
      kept.push_back(mkGame(k, L_CBB, GS_LIVE, false, "ESPN+", 800 - i * 10));
    }
    kept.push_back(p5Pre);
    assert(isFullLiveSlate(kept));
    assert(applyLiveSlateFilter(kept, 50000));
    assert(kept.size() == MIN_LIVE_FILL_GAMES);
    assert(strEq(kept.front().key, "2:100") && strEq(kept.back().key, "2:105"));
  }

  // Scenario 4: 2 primary live + 6 live mid-majors -> full live slate padded to MIN_LIVE_FILL_GAMES (2 + 4 = 6).
  {
    std::vector<GameInfo> kept;
    kept.push_back(mkGame("2:200", L_CBB, GS_LIVE, true, "ESPN", 1160));
    kept.push_back(mkGame("6:201", L_NBA, GS_LIVE, false, "TNT", 1150));
    for (int i = 0; i < 6; ++i) {
      char k[12];
      snprintf(k, sizeof(k), "2:%d", 300 + i);
      kept.push_back(mkGame(k, L_CBB, GS_LIVE, false, "ESPN+", 800 - i * 10));
    }
    kept.push_back(p5Pre);
    assert(isFullLiveSlate(kept));
    assert(applyLiveSlateFilter(kept, 50000));
    assert(kept.size() == MIN_LIVE_FILL_GAMES);
    assert(strEq(kept[0].key, "2:200") && strEq(kept[1].key, "6:201") && strEq(kept[5].key, "2:303"));
  }

  // Scenario 4b: Sparse primary live slate (2 primary + 1 mid-major = 3 live < 6) keeps
  // today's primary upcoming games for break/timeout cycling while dropping old finals and future-day games.
  {
    const time_t todayTs = 1797091200;
    const time_t tomorrowTs = todayTs + 86400;
    std::vector<GameInfo> kept = {
        mkGame("1:bowl", L_CFB, GS_LIVE, true, "ESPN", 1440, false, todayTs),
        mkGame("3:wbb", L_WCBB, GS_LIVE, true, "ESPN+", 1230, false, todayTs),
        mkGame("2:mid", L_CBB, GS_LIVE, false, "ESPN+", 570, false, todayTs),
        mkGame("0:oldFin", L_NFL, GS_FINAL, false, "CBS", 110, false, todayTs - 86400),
        mkGame("2:todayPre", L_CBB, GS_PRE, true, "ESPN", 90, false, todayTs + 3600),
        mkGame("0:tomPre", L_NFL, GS_PRE, false, "CBS", 80, false, tomorrowTs),
        mkGame("2:midPre", L_CBB, GS_PRE, false, "ESPN+", 0, false, todayTs + 3600),
    };
    assert(!isFullLiveSlate(kept));
    auto isToday = [&](time_t ep) { return ep >= todayTs && ep < tomorrowTs; };
    assert(applyLiveSlateFilter(kept, 50000, nullptr, isToday));  // clears yest/tom caches
    assert(kept.size() == 4);  // 3 live + 1 today primary upcoming (no old final, no tomorrow, no mid-major pre)
    assert(strEq(kept[0].key, "1:bowl") && strEq(kept[1].key, "3:wbb") &&
           strEq(kept[2].key, "2:mid") && strEq(kept[3].key, "2:todayPre"));
  }

  // Scenario 5: 6+ primary live -> drops all unpinned live mid-majors, keeps pinned live mid-major & fresh final.
  {
    std::vector<GameInfo> kept;
    for (int i = 0; i < 6; ++i) {
      char k[12];
      snprintf(k, sizeof(k), "2:%d", 400 + i);
      kept.push_back(mkGame(k, L_CBB, GS_LIVE, true, "ESPN", 1160 - i));
    }
    kept.push_back(mkGame("2:500", L_CBB, GS_LIVE, false, "ESPN+", 800));
    kept.push_back(mkGame("2:501", L_CBB, GS_LIVE, false, "ESPN+", 790));  // pinned!
    GameInfo freshMidFin = mkGame("2:502", L_CBB, GS_FINAL, false, "ESPN+", 500);
    freshMidFin.wentFinalMs = 45000;
    kept.push_back(freshMidFin);
    kept.push_back(p5Pre);
    assert(applyLiveSlateFilter(kept, 50000, "2:501"));
    assert(kept.size() == 8);  // 6 primary live + pinned mid-major + fresh final mid-major.
    assert(strEq(kept[6].key, "2:501") && strEq(kept[7].key, "2:502"));
    // Once fresh final expires, it drops cleanly too.
    assert(applyLiveSlateFilter(kept, 45000 + FRESH_FINAL_KEEP_MS, "2:501"));
    assert(kept.size() == 7);
  }

  // RotationEngine mixed noon mode: 2 live mid-majors + primary upcoming games cycle together.
  const time_t wallToday = 1797091200;  // 2026-12-12 16:00:00 UTC
  const time_t futureDay = wallToday + 2 * 86400;
  uint8_t order[L_COUNT] = {L_NFL, L_CFB, L_CBB, L_WCBB, L_WNBA, L_MLB, L_NBA, L_NHL, L_PGA};
  std::vector<GameInfo> noon = {
      mkGame("2:mid1", L_CBB, GS_LIVE, false, "ESPN+", 600, false, wallToday),
      mkGame("2:mid2", L_CBB, GS_LIVE, false, "ESPN+", 550, false, wallToday),
      mkGame("3:favPre", L_WCBB, GS_PRE, true, "ESPN+", 600, true, wallToday + 3600),
      mkGame("2:p5Pre", L_CBB, GS_PRE, true, "ESPN", 90, false, wallToday + 7200),
      mkGame("0:nflSun", L_NFL, GS_PRE, false, "CBS", 80, false, futureDay),
  };
  RotationEngine rot;
  GameInfo out;
  uint32_t el = 0, dw = 0;
  bool multi = false;
  const char* wantNoon[5] = {"2:mid1", "2:mid2", "3:favPre", "2:p5Pre", "0:nflSun"};
  uint32_t t = 1000;
  for (int i = 0; i < 5; ++i) {
    assert(rot.current(noon, t, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
    assert(multi && rot.cycle.size() == 5 && strEq(out.key, wantNoon[i]) && dw == 7000);
    t += 7000;
  }

  // When a live mid-major finishes during mixed mode, it flashes FINAL once (10s) and then
  // does not reappear as an idle final while waiting to age out of the board.
  noon[0].state = GS_FINAL;
  noon[0].wentFinalMs = t;
  assert(rot.current(noon, t, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(strEq(out.key, "2:mid1") && out.state == GS_FINAL && dw == 10000);
  t += 10000;
  assert(rot.current(noon, t, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(rot.cycle.size() == 4 && strEq(out.key, "2:mid2"));

  // As soon as a primary game (whose upcoming card was already seen) tips off, rotation
  // switches immediately to pure live mode (excluding upcoming games).
  noon[3].state = GS_LIVE;
  noon[3].priority = 1160;
  noon[3].observedMs = t;
  t += 1000;
  assert(rot.current(noon, t, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(multi && rot.cycle.size() == 2 && strEq(out.key, "2:p5Pre") && el == 0);

  // When 0 primary games are live and >= MIN_LIVE_FILL_GAMES mid-majors are live, upcoming games stay out.
  std::vector<GameInfo> sixMids;
  for (int i = 0; i < (int)MIN_LIVE_FILL_GAMES; ++i) {
    char k[12];
    snprintf(k, sizeof(k), "2:m%d", i);
    sixMids.push_back(mkGame(k, L_CBB, GS_LIVE, false, "ESPN+", 600 - i, false, wallToday));
  }
  sixMids.push_back(mkGame("0:nflPre", L_NFL, GS_PRE, false, "CBS", 80, false, wallToday + 3600));
  RotationEngine rotSix;
  assert(rotSix.current(sixMids, 1000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(rotSix.cycle.size() == MIN_LIVE_FILL_GAMES && strEq(out.key, "2:m0"));

  // Covering a favorite's confirmed timeout with only 2 live mid-majors (< 6) includes today's
  // upcoming primary games, while >= 6 other live games keep upcoming games out.
  std::vector<GameInfo> favBreak = {
      mkGame("2:fav", L_CBB, GS_LIVE, true, "ESPN", 2700, true, wallToday),
      mkGame("2:m1", L_CBB, GS_LIVE, false, "ESPN+", 600, false, wallToday),
      mkGame("2:m2", L_CBB, GS_LIVE, false, "ESPN+", 550, false, wallToday),
      mkGame("0:nflPre", L_NFL, GS_PRE, false, "CBS", 80, false, wallToday + 3600),
      mkGame("0:nflFuture", L_NFL, GS_PRE, false, "CBS", 80, false, futureDay),
  };
  favBreak[0].confirmedTimeout = true;
  RotationEngine rotBreak;
  assert(rotBreak.current(favBreak, 2000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(rotBreak.cycle.size() == 3 && strEq(out.key, "2:m1") && dw == 7000);  // 2 live + 1 today upcoming (no future day)
  for (int i = 3; i <= 6; ++i) {
    char k[12];
    snprintf(k, sizeof(k), "2:m%d", i);
    favBreak.push_back(mkGame(k, L_CBB, GS_LIVE, false, "ESPN+", 550 - i, false, wallToday));
  }
  RotationEngine rotBusyBreak;
  assert(rotBusyBreak.current(favBreak, 2000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(rotBusyBreak.cycle.size() == 6 && strEq(out.key, "2:m1"));

  printf("[PASS] ESPN+ non-national, mid-major live-only backfill, and sparse noon mixed rotation\n");
}

static void testSpotlightFocusAndSmallSlateDwell() {
  const time_t wallToday = 1797091200;  // 2026-12-12 16:00:00 UTC
  const time_t futureDay = wallToday + 2 * 86400;
  uint8_t order[L_COUNT] = {L_NFL, L_CFB, L_CBB, L_WCBB, L_WNBA, L_MLB, L_NBA, L_NHL, L_PGA};
  auto mk = [&](const char* key, LeagueId lg, GameState st, bool pwr, const char* bc,
                int prio, bool spot = false, bool marquee = false, bool fav = false, time_t ep = 0) {
    GameInfo g;
    copyStr(g.key, sizeof(g.key), key);
    g.league = lg;
    g.state = st;
    g.isPowerConf = pwr;
    g.isSpotlight = spot;
    g.isPrimetime = marquee;
    g.isFavorite = fav;
    g.priority = prio;
    g.startEpoch = ep ? ep : wallToday;
    g.observedMs = 1000;
    copyStr(g.broadcast, sizeof(g.broadcast), bc);
    return g;
  };

  // Real-world slate: CFB bowl (Spotlight) + Top-25 WBB (primary) + Mid-major MBB + today upcoming + future upcoming.
  GameInfo bowl = mk("1:nebFla", L_CFB, GS_LIVE, true, "ESPN", 1440, true);
  GameInfo wbb = mk("3:top25", L_WCBB, GS_LIVE, true, "ESPN+", 1230);
  wbb.awayRank = 14;
  GameInfo mid = mk("2:midMbb", L_CBB, GS_LIVE, false, "ESPN+", 570);
  GameInfo laterBowl = mk("1:later", L_CFB, GS_PRE, true, "ABC", 200, true, false, false, wallToday + 7200);
  GameInfo tomNfl = mk("0:tomNfl", L_NFL, GS_PRE, false, "CBS", 80, true, false, false, futureDay);
  std::vector<GameInfo> games = {bowl, wbb, mid, laterBowl, tomNfl};

  RotationEngine rot;
  GameInfo out;
  uint32_t el = 0, dw = 0;
  bool multi = false;
  // 1. Bowl actively playing -> primary focus lock over WBB + mid-major MBB.
  assert(rot.current(games, 2000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(!multi && rot.cycle.size() == 1 && strEq(out.key, "1:nebFla"));

  // 2. Bowl confirmed timeout -> cycles WBB, mid-major MBB, AND today's upcoming game (not tomorrow's!).
  games[0].confirmedTimeout = true;
  assert(rot.current(games, 3000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(multi && rot.cycle.size() == 3 && strEq(out.key, "3:top25") && dw == 7000);
  assert(rot.current(games, 10000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(strEq(out.key, "2:midMbb") && dw == 7000);
  assert(rot.current(games, 17000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(strEq(out.key, "1:later") && dw == 7000);

  // 3. Bowl resumes -> snaps straight back to Nebraska vs Florida.
  games[0].confirmedTimeout = false;
  assert(rot.current(games, 19000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(!multi && strEq(out.key, "1:nebFla") && el == 0);

  // 4. Bowl halftime (GS_BREAK) -> cycles WBB, mid-major MBB, AND today's upcoming game.
  games[0].state = GS_BREAK;
  games[0].isHalftime = true;
  assert(rot.current(games, 25000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(multi && rot.cycle.size() == 3 && strEq(out.key, "3:top25"));
  games[0].state = GS_LIVE;
  games[0].isHalftime = false;

  // 5. Multiple big games live (2 bowls) -> cycles ONLY between those 2 bowls at extended dualDwell (21s).
  games.push_back(mk("1:bowl2", L_CFB, GS_LIVE, true, "ABC", 1420, true));
  assert(rot.current(games, 30000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(multi && rot.cycle.size() == 2 && strEq(out.key, "1:nebFla") && dw == 21000);

  // 6. Higher tier precedence: Marquee (CFP, Rank 2) takes focus over Spotlight bowls (Rank 1),
  // and Favorite (Rank 4) takes focus over Marquee!
  games.push_back(mk("1:cfp", L_CFB, GS_LIVE, true, "ESPN", 1700, true, true));
  assert(rot.current(games, 35000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(!multi && rot.cycle.size() == 1 && strEq(out.key, "1:cfp"));
  games.back().confirmedTimeout = true;
  assert(rot.current(games, 36000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(multi && strEq(out.key, "1:nebFla"));  // CFP timeout hands off to bowls first!
  games.back().confirmedTimeout = false;
  games.push_back(mk("2:fav", L_CBB, GS_LIVE, true, "ESPN", 2700, false, false, true));
  assert(rot.current(games, 37000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(!multi && rot.cycle.size() == 1 && strEq(out.key, "2:fav"));

  // 7. Solo bowl on halftime or confirmed timeout with 0 other live games cycles today's upcoming games.
  std::vector<GameInfo> soloBowl = {bowl, laterBowl, tomNfl};
  soloBowl[0].state = GS_BREAK;
  soloBowl[0].isHalftime = true;
  RotationEngine rotSoloHalf;
  assert(rotSoloHalf.current(soloBowl, 2000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(multi && rotSoloHalf.cycle.size() == 2 && strEq(out.key, "1:nebFla"));
  assert(rotSoloHalf.current(soloBowl, 25000, 7000, out, el, &multi, true, &dw, nullptr, order, false, wallToday));
  assert(strEq(out.key, "1:later"));
  soloBowl[0].state = GS_LIVE;
  soloBowl[0].isHalftime = false;
  soloBowl[0].confirmedTimeout = true;
  RotationEngine rotSoloTo;
  assert(rotSoloTo.current(soloBowl, 2000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(rotSoloTo.cycle.size() == 1 && strEq(out.key, "1:later"));
  soloBowl[0].confirmedTimeout = false;
  assert(rotSoloTo.current(soloBowl, 5000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(rotSoloTo.cycle.size() == 1 && strEq(out.key, "1:nebFla") && el == 0);

  // 8. Weighted dwell when rotating ordinary live games: primary game stays longer (21s) than mid-major filler (7s),
  // and 2-3 all-primary games use extended small-slate dwell (21s / 14s), while 4+ use baseDwellMs (7s).
  std::vector<GameInfo> weighted = {wbb, mid, mk("2:mid2", L_CBB, GS_LIVE, false, "ESPN+", 560)};
  RotationEngine rotW;
  assert(rotW.current(weighted, 1000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(strEq(out.key, "3:top25") && dw == 21000);
  assert(rotW.current(weighted, 22000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(strEq(out.key, "2:midMbb") && dw == 7000);
  assert(rotW.current(weighted, 29000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(strEq(out.key, "2:mid2") && dw == 7000);

  std::vector<GameInfo> threePrimary = {
      wbb,
      mk("2:p5a", L_CBB, GS_LIVE, true, "ESPN", 1160),
      mk("6:nba1", L_NBA, GS_LIVE, false, "TNT", 1150),
  };
  RotationEngine rot3;
  assert(rot3.current(threePrimary, 1000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(rot3.cycle.size() == 3 && dw == 14000);
  threePrimary.push_back(mk("7:nhl1", L_NHL, GS_LIVE, false, "ESPN", 1140));
  RotationEngine rot4;
  assert(rot4.current(threePrimary, 1000, 7000, out, el, &multi, false, &dw, nullptr, order, false, wallToday));
  assert(rot4.cycle.size() == 4 && dw == 7000);

  printf("[PASS] spotlight focus (bowls/NFL), break upcoming cover, tier precedence, and small-slate dwell\n");
}

int main() {
  testBoundedFeed();
  testBootFetchOrder();
  testOtaTriggers();
  testOtaDownloadRetries();
  testReleaseRules();
  testFootballPlayClock();
  testBasketballZeroClock();
  testQuarterBreaks();
  testCfbMarqueeRule();
  testMemoryGuardsAndLeagueOrder();
  testBalancedLiveFavorites();
  testFavoriteIntermissions();
  testConfirmedTimeoutRotation();
  testCyclingBreaksTimeoutsAndFreshFinals();
  testLiveSlateStorageAndFastBoot();
  testMidMajorLiveBackfillAndMixedRotation();
  testSpotlightFocusAndSmallSlateDwell();
  testRotationAcrossRefreshes();
  testFullBoardPass();
  testLiveOnlyTransitions();
  testHalftimeRecap();
  testRecapContinuity();
  testRecapPassesAcrossRefreshes();
  testRecapReservations();
  testHalftimeRefill();
  testRecapWindowAndStorage();
  testRecapFreshFinalAndTimeouts();
  testConfiguredRotationTime();
  testTieredPrioritiesAndLiveRegimes();
  testPrimaryLedColors();
  testTeamStripes();
  testGenericDefaultsAndBrightness();
  testCopyStrAndLayoutWidths();
  testStaleRegressionGuard();
  testRotationRules();
  testSemverAndSplashRender();
  printf("ALL CORE TESTS PASSED!\n");
  return 0;
}
