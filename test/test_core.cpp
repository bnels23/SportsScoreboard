#include <cassert>
#include <cstdio>
#include <type_traits>
#include <vector>

#define ENABLE_SERIAL_STREAM 0
#define USE_HUB75 0
#include "../include/Config.h"
#include "../include/FrameBuffer.h"
#include "../include/DisplayRenderer.h"
#include "../include/RotationEngine.h"

// Compile-time proof that GameInfo contains ZERO dynamic String/heap members!
static_assert(std::is_trivially_copyable<GameInfo>::value,
              "GameInfo must be trivially copyable (no heap String members) to prevent ESP32 heap fragmentation");

// Mirrors SportsFetcher::isStaleRegression for unit verification.
static bool isStaleRegression(const GameInfo& cur, const GameInfo& cand) {
  if (cur.state == GS_FINAL && cand.state != GS_FINAL) return true;
  if ((cur.state == GS_LIVE || cur.state == GS_BREAK) && cand.state == GS_PRE) return true;
  if ((cur.state == GS_LIVE || cur.state == GS_BREAK) && (cand.state == GS_LIVE || cand.state == GS_BREAK)) {
    if (cand.awayScore < cur.awayScore || cand.homeScore < cur.homeScore) return true;
    if (cur.league != L_MLB && cur.period > 0 && cand.period > 0) {
      if (cand.period < cur.period) return true;
      if (cand.period == cur.period) {
        if (cur.state == GS_BREAK && cand.state == GS_LIVE) return true;
        if (cur.clockSec >= 0 && cand.clockSec >= 0 && cand.clockSec > cur.clockSec &&
            cand.awayScore == cur.awayScore && cand.homeScore == cur.homeScore)
          return true;
      }
    }
  }
  return false;
}

static bool semverNewer(const char* a, const char* b) {
  int a1 = 0, a2 = 0, a3 = 0, b1 = 0, b2 = 0, b3 = 0;
  if (sscanf(a, "%d.%d.%d", &a1, &a2, &a3) != 3) return false;
  if (sscanf(b, "%d.%d.%d", &b1, &b2, &b3) != 3) return false;
  if (a1 != b1) return a1 > b1;
  if (a2 != b2) return a2 > b2;
  return a3 > b3;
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
  // Non-featured live game must NOT lock solo; must rotate with final game!
  assert(rot.current(games, 1000, 7000, out, elapsed, &hasMult));
  assert(hasMult == true);
  assert(strEq(out.key, "3:1001"));
  assert(rot.current(games, 10000, 7000, out, elapsed, &hasMult, true));
  assert(strEq(out.key, "0:2002"));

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

  // After 45s hold expires (still < 5m), 3:1001 has been shown 59s so it rotates to 0:2002,
  // and on cycling back to 3:1001 it gets the extended 30s fresh-final dwell!
  assert(rot.current(games, 70000, 7000, out, elapsed, &hasMult, false, &slotDwell));
  assert(hasMult == true);
  assert(strEq(out.key, "0:2002"));
  assert(rot.current(games, 85000, 7000, out, elapsed, &hasMult, true, &slotDwell));
  assert(strEq(out.key, "3:1001"));
  assert(slotDwell == 30000UL);

  // Manual pin overrides rotation cleanly.
  assert(rot.current(games, 90000, 7000, out, elapsed, &hasMult, false, &slotDwell, "0:2002"));
  assert(hasMult == false);
  assert(strEq(out.key, "0:2002"));

  // Full 16-game NFL upcoming slate + favorite heartbeat interleave (must advance past slot 14 without looping back!).
  RotationEngine rotBig;
  std::vector<GameInfo> big;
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
    nf.startEpoch = 1800000000 + i * 3600;
    big.push_back(nf);
  }
  uint32_t t = 1000;
  int seenNfl = 0;
  for (int step = 0; step < 19; step++) {
    assert(rotBig.current(big, t, 7000, out, elapsed, &hasMult, step > 0, &slotDwell));
    if (out.league == L_NFL) {
      seenNfl++;
      assert(slotDwell < 7000);  // Upcoming glance dwell is faster than baseDwellMs!
    }
    t += 5000;
  }
  assert(seenNfl >= 16);  // All 16 NFL upcoming games visited + favorite heartbeat interleaved!
  printf("[PASS] rotation marquee focus, fresh-final dwell, pin, 16-game NFL & heartbeat (%d NFL seen)\n", seenNfl);
}

static void testSemverAndSplashRender() {
  assert(semverNewer("1.2.0", "1.1.1"));
  assert(semverNewer("1.10.0", "1.2.0"));
  assert(!semverNewer("1.2.0", "1.2.0"));
  assert(!semverNewer("1.1.9", "1.2.0"));

  FrameBuffer fb;
  DisplayRenderer r(fb);
  r.splash(1200, 1.0f, "192.168.11.42");
  int litIpPixels = 0;
  for (int y = 24; y <= 28; y++)
    for (int x = 0; x < MATRIX_W; x++)
      if (fb.px[y][x][2] > 100) litIpPixels++;
  assert(litIpPixels > 40);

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
  uint8_t expect[L_COUNT] = {3, 0, 1, 2, 4, 5, 6, 7};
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
  printf("[PASS] memory ceilings, league order permutation & favorite-first user-ordered rotation\n");
}

int main() {
  testMemoryGuardsAndLeagueOrder();
  testGenericDefaultsAndBrightness();
  testCopyStrAndLayoutWidths();
  testStaleRegressionGuard();
  testRotationRules();
  testSemverAndSplashRender();
  printf("ALL CORE TESTS PASSED!\n");
  return 0;
}
