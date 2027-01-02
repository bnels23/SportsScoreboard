#pragma once
#include <Arduino.h>
#include <vector>
#include <stdarg.h>

#ifndef FW_VERSION
#define FW_VERSION "0.0.0"
#endif
#ifndef USE_HUB75
#define USE_HUB75 0
#endif
#ifndef ENABLE_SERIAL_STREAM
#define ENABLE_SERIAL_STREAM 1
#endif
#ifndef ENABLE_TIMEOUT_ROTATION
#define ENABLE_TIMEOUT_ROTATION 1
#endif

#define GITHUB_OWNER "bnels23"
#define GITHUB_REPO "SportsScoreboard"
static const char* REMOTE_CONFIG_URL =
    "https://raw.githubusercontent.com/bnels23/SportsScoreboard/main/remote/config.json";
static const char* REMOTE_VERSION_URL =
    "https://raw.githubusercontent.com/bnels23/SportsScoreboard/main/remote/version.json";
static const char* REMOTE_RELEASE_PREFIX =
    "https://github.com/bnels23/SportsScoreboard/releases/download/";
static constexpr time_t MIN_VALID_EPOCH = 1700000000;  // Nov 2023; required before TLS cert validity checks

// Universal HUB75 pinout: only safe, non-strapping output GPIOs, valid on 30-pin and 38-pin ESP32-WROOM-32 DevKits.
namespace Pins {
constexpr int PIN_R1 = 25, PIN_G1 = 26, PIN_B1 = 27, PIN_R2 = 14, PIN_G2 = 13, PIN_B2 = 33;
constexpr int PIN_A = 23, PIN_B = 22, PIN_C = 21, PIN_D = 19, PIN_CLK = 18, PIN_LAT = 4, PIN_OE = 32;
constexpr int BOOT_BTN = 0;
}  // namespace Pins

constexpr int MATRIX_W = 64;
constexpr int MATRIX_H = 32;
constexpr uint32_t SCORE_FLASH_MS = 3000;
constexpr uint32_t FINAL_FLASH_MS = 5000;
constexpr uint32_t FRESH_FINAL_HOLD_MS = 15000;
constexpr uint32_t FRESH_FINAL_KEEP_MS = 180000;
constexpr int MIN_BRIGHTNESS = 10;
constexpr int MAX_BRIGHTNESS = 220;

// Memory / game-count guardrails: keep the ESP32 rock-solid 24/7 (esp32_hub75 DMA leaves little heap).
constexpr int MIN_GAMES = 10;
constexpr int MAX_NONFAV_GAMES = 40;
constexpr int MAX_FAVORITE_GAMES = 12;
constexpr int HARD_MAX_BOARD_GAMES = MAX_NONFAV_GAMES + MAX_FAVORITE_GAMES;
constexpr int MAX_FOCUS_GAMES = 4;
constexpr size_t MIN_LIVE_FILL_GAMES = 6;
constexpr int HARD_MAX_KEPT_GAMES = 56;
constexpr int CONF_POOL_MAX = 28;
constexpr int FAV_POOL_MAX = 12;
constexpr uint32_t MIN_TLS_CONTIG_HEAP = 42000;
constexpr uint32_t MIN_EXTRA_BOARD_HEAP = 52000;

inline void copyStr(char* dst, size_t n, const char* src) {
  if (!dst || n == 0) return;
  if (!src) { dst[0] = '\0'; return; }
  strncpy(dst, src, n - 1);
  dst[n - 1] = '\0';
}
inline bool strEmpty(const char* s) { return !s || !s[0]; }
inline bool strEq(const char* a, const char* b) { return a && b && strcmp(a, b) == 0; }

enum LeagueId : uint8_t { L_NFL, L_CFB, L_CBB, L_WCBB, L_WNBA, L_MLB, L_NBA, L_NHL, L_PGA, L_COUNT };

inline bool supportsTimeoutRotation(LeagueId league) {
  return league < L_PGA;  // Golf uses tournament status in place of team plays.
}

struct LeagueInfo {
  const char* key;
  const char* path;
  const char* tag;
  bool defaultOn;
  bool college;
};

// Forces order[] into a valid permutation of all leagues (drops invalid/duplicate, appends missing).
inline void normalizeLeagueOrder(uint8_t order[L_COUNT]) {
  uint8_t out[L_COUNT];
  bool used[L_COUNT] = {false};
  int n = 0;
  for (int i = 0; i < L_COUNT; i++) {
    uint8_t v = order[i];
    if (v < L_COUNT && !used[v]) {
      used[v] = true;
      out[n++] = v;
    }
  }
  for (int i = 0; i < L_COUNT; i++)
    if (!used[i]) out[n++] = (uint8_t)i;
  for (int i = 0; i < L_COUNT; i++) order[i] = out[i];
}

inline const LeagueInfo& leagueInfo(int i) {
  static const LeagueInfo T[L_COUNT] = {
      {"nfl", "football/nfl", "NFL", true, false},
      {"cfb", "football/college-football", "CFB", true, true},
      {"cbb", "basketball/mens-college-basketball", "MBB", true, true},
      {"wcbb", "basketball/womens-college-basketball", "WBB", true, true},
      {"wnba", "basketball/wnba", "WNBA", true, false},
      {"mlb", "baseball/mlb", "MLB", false, false},
      {"nba", "basketball/nba", "NBA", false, false},
      {"nhl", "hockey/nhl", "NHL", false, false},
      {"pga", "golf/pga", "PGA", false, false},
  };
  return T[i];
}

struct FavoriteTeam {
  LeagueId league;
  String teamId;
  String abbr;
};

enum PrefConfBit : uint8_t {
  CONF_BIG12 = 1 << 0,
  CONF_BIG10 = 1 << 1,
  CONF_SEC   = 1 << 2,
  CONF_ACC   = 1 << 3,
  CONF_BEAST = 1 << 4,
};

// Keep team black just above the unlit matrix and neutral in RGB565.
constexpr uint32_t LED_TEAM_BLACK = 0x282828;

enum GameState : uint8_t { GS_PRE, GS_LIVE, GS_BREAK, GS_FINAL };
enum class TimeoutPlay : uint8_t {
  Missing, Other, Substitution, Full, TV, Team, Touchdown, FieldGoal, Conversion,
  FailedConversion, Safety, Turnover, FirstDown, Kickoff, EndPeriod
};

enum class GolfTier : uint8_t { Regular, Featured, Major };
struct GolfRow {
  char name[12];
  int8_t score;
  uint8_t holes;  // 0 = not started/unknown, 18 = F
};
struct GolfScores { GolfRow rows[3]; };
struct GolfBoard {
  GolfScores scores;
  char tournament[32];
  GolfTier tier;
  bool matchPlay;
};
static_assert(sizeof(GolfBoard) <= 76, "golf must fit in the team fields");

// Fixed-buffer POD-like struct: zero per-game heap allocations (prevents 24/7 ESP32 heap fragmentation).
struct GameInfo {
  char key[18] = "";       // league:eventId
  char eventId[14] = "";   // raw ESPN event id for fast single-event polling
  LeagueId league = L_NFL;
  GameState state = GS_PRE;
  int16_t period = 0;  // Share the four bytes before the payload with league and state.
  // The league determines which of these two fixed-size payloads is active.
  union {
    struct {
      char awayId[13], homeId[13], awayAbbr[8], homeAbbr[8];
      uint16_t awayConfId, homeConfId;
      uint32_t awayColor, homeColor;
      int awayScore, homeScore;
      uint32_t awaySecondary, homeSecondary;
      uint8_t awayRank, homeRank;
      TimeoutPlay timeoutPlay;  // Raw evidence. Only the fetch-side tracker reads it.
      bool confirmedTimeout;    // Released with the score through broadcast sync.
    };
    GolfBoard golf;
  };
  GameInfo() : awayId{}, homeId{}, awayAbbr{}, homeAbbr{}, awayConfId(0), homeConfId(0),
               awayColor(0xFFFFFF), homeColor(0xFFFFFF), awayScore(0), homeScore(0),
               awaySecondary(LED_TEAM_BLACK), homeSecondary(LED_TEAM_BLACK), awayRank(0), homeRank(0),
               timeoutPlay(TimeoutPlay::Missing), confirmedTimeout(false) {}
  int clockSec = -1;       // numeric seconds remaining in current period (-1 if N/A, e.g. MLB)
  bool isHalftime = false;
  bool inTimeout = false;  // soft stoppage: explicit TV/official timeout or unchanged clock >= 60s
  char statusText[16] = "";
  char clockText[10] = "";
  char broadcast[8] = "";
  char lastPlayId[20] = "";
  uint8_t possessionSide = 0;  // 0 none, 1 away, 2 home
  bool isFavorite = false;
  bool isPrimetime = false;
  bool isSpotlight = false;
  bool isPowerConf = false;
  bool isPreferredConf = false;
  bool isCrunchTime = false;
  bool isUpsetAlert = false;
  bool finalPending = false;
  uint16_t recapOrder = UINT16_MAX; // Fetch-side only. Zero means a result hasn't been shown yet.
  int priority = 0;
  time_t startEpoch = 0;
  uint32_t lastScoreChangeMs = 0;
  uint32_t lastClockChangeMs = 0;
  uint32_t lastFastPollMs = 0;
  uint32_t wentFinalMs = 0;
  uint8_t scoredSide = 0;
  uint8_t regressStrikes = 0;
  uint8_t syncDelaySec = 0;
  bool syncing = false;
  uint32_t observedMs = 0;
};

enum class SyncMode : uint8_t { Automatic, Custom, Off };
constexpr uint8_t MAX_SYNC_SECONDS = 60;
constexpr uint8_t MAX_SYNC_RULES = 20;

struct SyncRule {
  char station[7];  // Normalized broadcast code, or * for any station.
  LeagueId league;  // L_COUNT matches any sport.
  uint8_t seconds;
};

struct BroadcastSettings {
  SyncMode mode = SyncMode::Custom;
  uint8_t seconds = 20;
  uint8_t count = 3;
  SyncRule rules[MAX_SYNC_RULES] = {
    {"ESPN+", L_WCBB, 15}, {"ESPN+", L_CBB, 15}, {"ESPN+", L_COUNT, 10}
  };

  uint8_t delayFor(const GameInfo& game) const {
    if (mode == SyncMode::Off) return 0;
    if (mode == SyncMode::Custom) return seconds;
    int best = -1;
    uint8_t delay = 0;
    for (int i = 0; i < count; ++i) {
      const SyncRule& r = rules[i];
      const bool station = !strEq(r.station, "*");
      const bool sport = r.league != L_COUNT;
      if ((station && !strEq(r.station, game.broadcast)) || (sport && r.league != game.league)) continue;
      // Exact match, station default, sport default, then any game. Zero is an override.
      int rank = 2 * station + sport;
      if (rank > best) { best = rank; delay = r.seconds; }
    }
    return delay;
  }
};

// Kickoff, not network or day of week, distinguishes a night game from
// a Saturday afternoon playoff or a holiday broadcast. 23:00-03:59 UTC
// covers the evening NFL windows regardless of the board's own timezone.
inline bool isPrimetimeNfl(const GameInfo& g) {
  if (g.league != L_NFL || g.startEpoch <= MIN_VALID_EPOCH) return false;
  int hour = (g.startEpoch / 3600) % 24;
  return hour >= 23 || hour < 4;
}

struct GamePriority {
  bool shareNfl = false;
  bool boost[L_COUNT];

  GamePriority() { for (auto& b : boost) b = true; }

  bool operator!=(const GamePriority& other) const {
    return shareNfl != other.shareNfl || memcmp(boost, other.boost, sizeof(boost)) != 0;
  }
  // Preserve the event's intrinsic marquee/spotlight flags for OTA protection and
  // re-evaluate user choices on cached and broadcast-delayed games.
  bool top(const GameInfo& g) const {
    return g.isFavorite || (shareNfl && isPrimetimeNfl(g));
  }
  bool marquee(const GameInfo& g) const {
    return boost[g.league] && g.isPrimetime;
  }
  bool spotlight(const GameInfo& g) const {
    return boost[g.league] && g.isSpotlight;
  }
  bool featured(const GameInfo& g) const {
    return top(g) || marquee(g) || spotlight(g);
  }
  int rank(const GameInfo& g) const {
    if (g.isFavorite) return 4;
    if (top(g)) return 3;
    if (marquee(g)) return 2;
    if (spotlight(g)) return 1;
    return 0;
  }
};

struct Settings {
  BroadcastSettings broadcastSync;
  GamePriority gamePriority;
  int configVersion = 0;
  bool userCustomized = false;
  int brightness = 160;
  int rotationSec = 7;
  int maxGames = 32;
  uint8_t collegeScope = 1;   // 0 = Top 25 + Favorites, 1 = Power 4/5 + Top 25
  uint8_t prefConfMask = 0;   // PrefConfBit mask to sort preferred conferences first
  bool quietHoursEnabled = false;
  int quietStartMin = 22 * 60 + 30;
  int quietEndMin = 6 * 60 + 30;
  bool dimModeEnabled = false;
  int dimStartMin = 21 * 60;
  int dimEndMin = 7 * 60;
  int dimBrightness = 35;
  String hostname = "scoreboard";
  String tzPosix = "CST6CDT,M3.2.0,M11.1.0";
  bool autoRemoteSync = true;
  bool leagueOn[L_COUNT];
  uint8_t leagueOrder[L_COUNT];
  std::vector<FavoriteTeam> favorites;
};

// Generic factory defaults: no hardcoded personal favorites so new boards start clean.
inline void setDefaultFavorites(Settings& s) { s.favorites.clear(); }

inline Settings defaultSettings() {
  Settings s;
  for (int i = 0; i < L_COUNT; i++) {
    s.leagueOn[i] = leagueInfo(i).defaultOn;
    s.leagueOrder[i] = (uint8_t)i;
  }
  setDefaultFavorites(s);
  return s;
}

// Shared lock for settings + games, serial lock, and netTask watchdog heartbeat.
inline volatile uint32_t& netWatchdogMs() {
  static volatile uint32_t ms = 0;
  return ms;
}
inline void kickNetWatchdog() {
  uint32_t m = millis();
  netWatchdogMs() = m ? m : 1;
}
inline SemaphoreHandle_t globalLock() {
  static SemaphoreHandle_t m = xSemaphoreCreateRecursiveMutex();
  return m;
}
struct LockGuard {
  LockGuard() { xSemaphoreTakeRecursive(globalLock(), portMAX_DELAY); }
  ~LockGuard() { xSemaphoreGiveRecursive(globalLock()); }
};
inline SemaphoreHandle_t serialLock() {
  static SemaphoreHandle_t m = xSemaphoreCreateMutex();
  return m;
}
inline void logf(const char* fmt, ...) {
  char buf[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  xSemaphoreTake(serialLock(), portMAX_DELAY);
  Serial.print("[LOG] ");
  Serial.println(buf);
  xSemaphoreGive(serialLock());
}
