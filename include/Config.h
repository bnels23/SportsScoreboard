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

enum LeagueId : uint8_t { L_NFL, L_CFB, L_CBB, L_WCBB, L_WNBA, L_MLB, L_NBA, L_NHL, L_COUNT };

struct LeagueInfo {
  const char* key;
  const char* path;
  const char* tag;
  bool defaultOn;
  bool college;
};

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
  };
  return T[i];
}

struct FavoriteTeam {
  LeagueId league;
  String teamId;
  String abbr;
};

enum GameState : uint8_t { GS_PRE, GS_LIVE, GS_BREAK, GS_FINAL };

struct GameInfo {
  String key;      // league:eventId
  String eventId;  // raw ESPN event id for fast single-event polling
  LeagueId league = L_NFL;
  String awayId, homeId, awayAbbr, homeAbbr;
  uint32_t awayColor = 0xFFFFFF, homeColor = 0xFFFFFF;
  int awayScore = 0, homeScore = 0;
  int awayRank = 0, homeRank = 0;
  GameState state = GS_PRE;
  int period = 0;
  int clockSec = -1;       // numeric seconds remaining in current period (-1 if N/A, e.g. MLB)
  bool isHalftime = false;
  bool inTimeout = false;  // soft stoppage: explicit TV/official timeout or unchanged clock >= 60s
  String statusText, clockText, broadcast, lastPlayId;
  uint8_t possessionSide = 0;  // 0 none, 1 away, 2 home
  bool isFavorite = false;
  bool isPrimetime = false;
  int priority = 0;
  time_t startEpoch = 0;
  uint32_t lastScoreChangeMs = 0;
  uint32_t lastClockChangeMs = 0;
  uint32_t lastFastPollMs = 0;
  uint8_t scoredSide = 0;
  uint8_t regressStrikes = 0;
};

struct Settings {
  int configVersion = 0;
  int brightness = 160;
  int rotationSec = 7;
  int maxGames = 18;
  bool quietHoursEnabled = false;
  int quietStartMin = 22 * 60 + 30;
  int quietEndMin = 6 * 60 + 30;
  String tzPosix = "CST6CDT,M3.2.0,M11.1.0";
  bool autoRemoteSync = true;
  bool showLiveDot = true;
  bool leagueOn[L_COUNT];
  std::vector<FavoriteTeam> favorites;
};

inline void setDefaultFavorites(Settings& s) {
  s.favorites.clear();
  const LeagueId col[3] = {L_CFB, L_CBB, L_WCBB};
  for (LeagueId l : col) {
    s.favorites.push_back({l, "66", "ISU"});
    s.favorites.push_back({l, "2460", "UNI"});
    s.favorites.push_back({l, "2294", "IOWA"});
  }
  s.favorites.push_back({L_WNBA, "5", "IND"});
}

inline Settings defaultSettings() {
  Settings s;
  for (int i = 0; i < L_COUNT; i++) s.leagueOn[i] = leagueInfo(i).defaultOn;
  setDefaultFavorites(s);
  return s;
}

// Shared lock for settings + games, and a serial lock so logs never split a video frame.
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
