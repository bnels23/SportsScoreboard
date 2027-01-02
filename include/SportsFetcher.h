#pragma once
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <algorithm>
#include <time.h>
#include "Config.h"
#include "GameTimeouts.h"
#include "TeamColors.h"
#include "RootCerts.h"
#include "RemoteUpdater.h"
#include <functional>
#include "EventStream.h"
#include "GolfFeed.h"
#include "GameSelection.h"

namespace SportsUtil {

inline long daysFromCivil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  const long era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (long)doe - 719468;
}

// "2026-12-05T01:00Z" -> epoch
inline time_t parseIso(const char* s) {
  int y, mo, d, h, mi;
  if (!s || sscanf(s, "%d-%d-%dT%d:%d", &y, &mo, &d, &h, &mi) != 5) return 0;
  return (time_t)(daysFromCivil(y, mo, d) * 86400L + h * 3600L + mi * 60L);
}

inline String formatStart(time_t epoch, time_t now) {
  struct tm t, n;
  localtime_r(&epoch, &t);
  localtime_r(&now, &n);
  static const char* DOW[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  static const char* MON[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  int h12 = t.tm_hour % 12;
  if (h12 == 0) h12 = 12;
  const char* ap = t.tm_hour >= 12 ? "PM" : "AM";
  char tmStr[12];
  if (t.tm_min == 0) snprintf(tmStr, sizeof(tmStr), "%d%s", h12, ap);
  else snprintf(tmStr, sizeof(tmStr), "%d:%02d%s", h12, t.tm_min, ap);
  char out[24];
  bool sameDay = t.tm_yday == n.tm_yday && t.tm_year == n.tm_year;
  double diff = difftime(epoch, now);
  if (sameDay) {
    // Renderer styles "TODAY " as a compact 3x5 tag next to the 5x7 time (max 58px even for "TODAY 12:30PM").
    snprintf(out, sizeof(out), "TODAY %s", tmStr);
  } else if (diff < 6 * 86400.0) {
    snprintf(out, sizeof(out), "%s %s", DOW[t.tm_wday], tmStr);
  } else {
    snprintf(out, sizeof(out), "%s %d", MON[t.tm_mon], t.tm_mday);
  }
  return String(out);
}

inline String periodLabel(LeagueId lg, int period, bool so = false) {
  if (lg == L_CBB) {
    if (period == 1) return "1H";
    if (period == 2) return "2H";
    return period == 3 ? "OT" : String(period - 2) + "OT";
  }
  if (lg == L_NHL) {
    if (so) return "SO";
    if (period <= 3) return "P" + String(period);
    return period == 4 ? "OT" : String(period - 3) + "OT";
  }
  if (period <= 4) return "Q" + String(period);
  return period == 5 ? "OT" : String(period - 4) + "OT";
}

inline int regulationPeriods(LeagueId lg) {
  if (lg == L_CBB) return 2;
  if (lg == L_NHL) return 3;
  if (lg == L_MLB) return 99;
  return 4;
}

inline String normalizeBroadcast(const char* raw) {
  if (!raw || !*raw) return "";
  String s = raw;
  s.trim();
  String u = s;
  u.toUpperCase();
  if (u == "ESPN PLUS" || u == "ESPN +") return "ESPN+";
  if (u.startsWith("APPLE TV")) return "APPLE";
  if (u.startsWith("PARAMOUNT")) return "PARA+";
  if (u.startsWith("AMAZON PRIME") || u == "AMZN") return "PRIME";
  if (u == "NBA TV") return "NBATV";
  if (u == "GOLF CHNL" || u == "GOLF CHANNEL") return "GOLF";
  if (u.startsWith("USA NET")) return "USA";
  if (u.startsWith("MLB NETWORK")) return "MLBN";
  if (u.startsWith("NHL NETWORK")) return "NHLN";
  if (u.startsWith("SEC NETWORK")) return "SECN";
  if (u.startsWith("ACC NETWORK")) return "ACCN";
  if (u.startsWith("PRIME")) return "PRIME";
  if (u.indexOf("PEACOCK") >= 0) return "PEACK";
  if (u.indexOf("NETFLIX") >= 0) return "NFLX";
  if (u.indexOf("NFL NETWORK") >= 0 || u == "NFLN") return "NFLN";
  if (u.indexOf("BIG TEN") >= 0) return "BTN";
  if (u.indexOf("CBS SPORTS") >= 0) return "CBSSN";
  if (u.length() > 6) u = u.substring(0, 6);
  u.trim();
  return u;
}

// Maps ESPN conferenceId to our PrefConfBit mask (verified against live ESPN API).
// CFB Power 4: ACC=1, Big 12=4, Big Ten=5, SEC=8.
// CBB/WCBB Power 5: ACC=2, Big East=4, Big Ten=7, Big 12=8, SEC=23.
inline uint8_t confBitFor(LeagueId lg, uint16_t confId) {
  if (lg == L_CFB) {
    if (confId == 4) return CONF_BIG12;
    if (confId == 5) return CONF_BIG10;
    if (confId == 8) return CONF_SEC;
    if (confId == 1) return CONF_ACC;
    return 0;
  }
  if (lg == L_CBB || lg == L_WCBB) {
    if (confId == 8) return CONF_BIG12;
    if (confId == 7) return CONF_BIG10;
    if (confId == 23) return CONF_SEC;
    if (confId == 2) return CONF_ACC;
    if (confId == 4) return CONF_BEAST;
    return 0;
  }
  return 0;
}

inline bool isPowerConfGame(const GameInfo& g) {
  if (!leagueInfo(g.league).college) return false;
  if (confBitFor(g.league, g.awayConfId) || confBitFor(g.league, g.homeConfId)) return true;
  // Include Notre Dame (teamId 87) in Power 4 CFB coverage.
  if (g.league == L_CFB && (strEq(g.awayId, "87") || strEq(g.homeId, "87"))) return true;
  return false;
}

inline bool matchesPrefConf(const GameInfo& g, uint8_t mask) {
  if (!mask) return false;
  uint8_t bits = confBitFor(g.league, g.awayConfId) | confBitFor(g.league, g.homeConfId);
  return (bits & mask) != 0;
}

inline void computeDramaFlags(GameInfo& g) {
  g.isCrunchTime = false;
  g.isUpsetAlert = false;
  bool live = (g.state == GS_LIVE);
  bool active = (g.state == GS_LIVE || g.state == GS_BREAK);
  if (!active || g.league == L_MLB) return;

  int diff = abs(g.awayScore - g.homeScore);
  int reg = regulationPeriods(g.league);
  if (live && g.period >= reg) {
    bool lateClock = (g.period > reg) || (g.clockSec >= 0 && g.clockSec <= (g.league == L_NFL || g.league == L_CFB || g.league == L_NHL ? 300 : 240));
    if (lateClock) {
      if ((g.league == L_NFL || g.league == L_CFB) && diff <= 8) g.isCrunchTime = true;
      else if ((g.league == L_CBB || g.league == L_WCBB || g.league == L_WNBA || g.league == L_NBA) && diff <= 6) g.isCrunchTime = true;
      else if (g.league == L_NHL && diff <= 1) g.isCrunchTime = true;
    }
  }

  // Upset alert: unranked team leading a ranked team in the 2nd half (or within 4 pts in the final period).
  bool oneRanked = (g.awayRank > 0) != (g.homeRank > 0);
  int secondHalf = (g.league == L_CBB) ? 2 : 3;
  if (oneRanked && g.period >= secondHalf) {
    int underdogLead = (g.awayRank == 0) ? (g.awayScore - g.homeScore) : (g.homeScore - g.awayScore);
    if (underdogLead > 0 || (g.period >= reg && underdogLead >= -4)) {
      g.isUpsetAlert = true;
    }
  }
}

using ::isNationalBroadcast;

inline bool isPrimetimeEtWindow(time_t epoch) {
  if (epoch <= 0) return false;
  // Fixed US Eastern Standard (UTC-5): Mon-Fri games or Sat/Sun >= 6 PM EST (7 PM EDT).
  long etSec = (long)epoch - 5L * 3600L;
  long etDay = etSec >= 0 ? (etSec / 86400L) : ((etSec - 86399L) / 86400L);
  int etHour = (int)((etSec - etDay * 86400L) / 3600L);
  int etDow = (int)(((etDay + 4) % 7 + 7) % 7);  // 0=Sun..6=Sat
  return (etDow >= 1 && etDow <= 5) || etHour >= 18;
}

// Marquee games that earn focus lock when live: Primetime/Playoff NFL, regular-season primetime
// ranked CFB, CFP/Top-25 bowls, March Madness, WNBA Playoffs, and pro postseason games.
inline bool isMarqueeGame(const GameInfo& g, int seasonType, const char* noteHeadline) {
  String note = noteHeadline ? String(noteHeadline) : String("");
  note.toUpperCase();
  bool post = (seasonType == 3);
  bool nat = isNationalBroadcast(g.broadcast);

  if (g.league == L_NFL) return post || isPrimetimeNfl(g);

  if (g.league == L_CFB) {
    bool cfpNote = note.indexOf("PLAYOFF") >= 0 || note.indexOf("CFP") >= 0 || note.indexOf("CHAMPIONSHIP") >= 0;
    return isMarqueeCfb(post, g.awayRank > 0, g.homeRank > 0, nat,
                        isPrimetimeEtWindow(g.startEpoch), cfpNote);
  }

  if (g.league == L_CBB || g.league == L_WCBB) {
    bool top25Matchup = g.awayRank > 0 && g.homeRank > 0;
    if (top25Matchup) return true;
    if (!post) return false;
    bool ncaaNote = note.indexOf("NCAA") >= 0 || note.indexOf("MARCH") >= 0 || note.indexOf("FINAL FOUR") >= 0 ||
                    note.indexOf("ELITE") >= 0 || note.indexOf("SWEET") >= 0 || note.indexOf("CHAMPIONSHIP") >= 0 ||
                    note.indexOf("TOURNAMENT") >= 0;
    return ncaaNote || nat;
  }

  if (g.league == L_WNBA || g.league == L_MLB || g.league == L_NBA || g.league == L_NHL) {
    return post;
  }
  return false;
}

// Spotlight games (Rank 1 — below Favorites and Marquee, above ordinary live rotation):
// CFB bowls/postseason, regular-season nationally televised ranked CFB, regular-season NFL,
// and linear-TV postseason college basketball.
inline bool isSpotlightGame(const GameInfo& g, int seasonType) {
  bool post = (seasonType == 3);
  bool nat = isNationalBroadcast(g.broadcast);
  if (g.league == L_NFL) return true;
  if (g.league == L_CFB) return post || ((g.awayRank > 0 || g.homeRank > 0) && nat);
  if (g.league == L_CBB || g.league == L_WCBB) return post && nat;
  return false;
}

inline bool isDigitsOnly(const char* s) {
  if (!s || !*s) return false;
  size_t len = strlen(s);
  if (len > 12) return false;
  for (size_t i = 0; i < len; i++) {
    if (s[i] < '0' || s[i] > '9') return false;
  }
  return true;
}
inline bool isDigitsOnly(const String& s) { return isDigitsOnly(s.c_str()); }

// A missing score isn't evidence of a scoreless game.
inline int scoreOf(JsonVariantConst s) {
  if (s.is<JsonObjectConst>()) s = s["displayValue"].isNull() ? s["value"] : s["displayValue"];
  if (s.is<int>()) return s.as<int>();
  const char* text = s.as<const char*>();
  return isDigitsOnly(text) ? atoi(text) : -1;
}

inline bool isTimeoutPlayType(const char* raw) {
  if (!raw || !*raw) return false;
  String u = raw;
  u.toUpperCase();
  return u.indexOf("TIMEOUT") >= 0 || u.indexOf("TWO-MINUTE") >= 0 || u.indexOf("COMMERCIAL") >= 0 ||
         u.indexOf("TV TIME") >= 0 || u.indexOf("OFFICIAL") >= 0;
}

}  // namespace SportsUtil

class SportsFetcher {
 public:
  GamePriority rules;  // Snapshot for this sweep and intervening fast polls.
  // Metadata-only caches (no per-entry vectors): game data lives in the two small bounded pools below.
  struct FavCache {
    char key[16] = "";  // league:teamId
    char groupId[8] = "";
    uint32_t at = 0;
    time_t nextStartEpoch = 0;
  };
  struct ConfCache {
    char key[12] = "";  // league:groupId
    char todayDate[10] = "";
    char yestDate[10] = "";
    uint32_t todayAt = 0;
    uint32_t yestAt = 0;
    bool todayHadLive = false;
    bool yestHadLive = false;
    time_t nextStartEpoch = 0;
  };
  struct DayCache {
    String date;
    uint32_t at = 0;
    bool hadLive = false;
    bool liveOnly = false;
    bool fastSubset = false;
    bool moreResults = false;
    time_t nextStartEpoch = 0;
    std::vector<GameInfo> games;
  };

  std::vector<GameInfo> confPool;  // hard-capped at CONF_POOL_MAX
  std::vector<GameInfo> favPool;   // hard-capped at FAV_POOL_MAX
  std::vector<FavCache> favCache;
  std::vector<ConfCache> confCache;
  DayCache todayCache[L_COUNT];
  DayCache yestCache[L_COUNT];
  DayCache tomCache[L_COUNT];
  String lastError;
  uint32_t lastFetchMs = 0;
  int consecHttpFails = 0;
  bool memoryPressure = false;

  static size_t largestDataBlock() {
    return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  }

  bool canHandshake() {
    // Internal instruction RAM is included in ESP.getMaxAllocHeap(), but cannot
    // hold the two byte-addressable TLS record buffers.
    if (largestDataBlock() >= 17408 && ESP.getFreeHeap() >= 52000) return true;
    memoryPressure = true;
    return false;
  }

  void transportError(WiFiClientSecure& client) {
    char msg[96] = {};
    const int err = client.lastError(msg, sizeof(msg));
    if (err == -0x7F00 || err == -0x2880 || largestDataBlock() < 34000) {
      memoryPressure = true;
      logf("TLS recovery queued err=%d dataBlock=%u", err, (unsigned)largestDataBlock());
    }
  }

  std::function<void()> serviceFocus;
  std::function<void(const GameInfo&)> onLiveFocus;
  std::function<void()> onFavoritesChecked;
  bool hadFreshData = false;
  bool refillSoon = false;
  bool partial = false;
  bool bootComplete = false;
  bool todayFastChecked = false;
  bool favGroupsDirty = false;

  struct TlsBusyGuard {
    SportsFetcher* owner = nullptr;
    explicit TlsBusyGuard(SportsFetcher* f = nullptr) : owner(f) {
      // Do not cancel an entire sweep for an incoming dashboard request.
      uint32_t until = app().portalUntilMs;
      while (until && !deadlineDue(millis(), until)) vTaskDelay(pdMS_TO_TICKS(20));
      if (app().portalUntilMs == until) app().portalUntilMs = 0;
      app().netTlsBusy = true;
    }
    ~TlsBusyGuard() {
      app().netTlsBusy = false;
      // Give a deferred dashboard queue request a bounded window between handshakes.
      if (app().queueWaiting) {
        app().queueWaiting = false;
        if (owner && ESP.getFreeHeap() < 60000) owner->resetConnection();
        vTaskDelay(pdMS_TO_TICKS(400));
      }
    }
  };

  // Single persistent TLS client reused across ESPN keep-alive requests so we never
  // hold two mbedTLS contexts in RAM or pay a fresh TLS handshake per league.
  WiFiClientSecure fastClient;
  HTTPClient fastHttp;

  SportsFetcher() {
    fastClient.setCACert(FEED_CA);
    fastClient.setHandshakeTimeout(10);
    fastHttp.setReuse(true);
    static const char* kRespHeaders[] = {"Transfer-Encoding"};
    fastHttp.collectHeaders(kRespHeaders, 1);
  }

  void resetConnection() {
    // CRITICAL: stop() TLS socket BEFORE end() so HTTPClient::disconnect() never blocks in flush()!
    fastClient.stop();
    fastHttp.end();
  }

  // Releases every optional secondary cache so OTA / live polling get maximum contiguous heap.
  void freeSecondaryCaches() {
    for (int i = 0; i < L_COUNT; i++) {
      tomCache[i].games.clear();
      tomCache[i].games.shrink_to_fit();
      tomCache[i].at = 0;
      yestCache[i].games.clear();
      yestCache[i].games.shrink_to_fit();
      yestCache[i].at = 0;
    }
    confPool.clear();
    confPool.shrink_to_fit();
    for (auto& c : confCache) { c.todayAt = 0; c.yestAt = 0; }
  }

  void invalidateSchedule() {
    freeSecondaryCaches();
    for (auto& cache : todayCache) cache.at = 0;
    favCache.clear();
    favPool.clear();
    confCache.clear();
  }

  // Merge incoming games into a bounded pool (replace by key, prune stale, keep best maxTotal).
  void mergePool(std::vector<GameInfo>& pool, std::vector<GameInfo>& incoming, size_t maxTotal, time_t now) {
    auto expired = [&](const GameInfo& g) {
      long finalMax = (g.league == L_NFL) ? 56L * 3600L : 28L * 3600L;
      if (g.state == GS_FINAL) return g.startEpoch < now - finalMax;
      return g.state == GS_PRE && g.startEpoch > 0 && g.startEpoch < now - 3L * 3600L;
    };
    pool.erase(std::remove_if(pool.begin(), pool.end(), expired), pool.end());
    if (!incoming.empty()) pool.reserve(maxTotal);
    for (const auto& g : incoming)
      if (!expired(g)) retainGame(pool, g, maxTotal, maxTotal, rules);
    std::sort(pool.begin(), pool.end(), higherPriority);
  }

  void updateConference(ConfCache& cc, std::vector<GameInfo>& fresh, const char* date, time_t now) {
    cc.todayAt = millis();
    copyStr(cc.todayDate, sizeof(cc.todayDate), date);
    cc.todayHadLive = false;
    cc.nextStartEpoch = 0;
    for (const auto& g : fresh) {
      if (g.state == GS_LIVE || g.state == GS_BREAK) cc.todayHadLive = true;
      if (g.state == GS_PRE && g.startEpoch > 0 && (!cc.nextStartEpoch || g.startEpoch < cc.nextStartEpoch))
        cc.nextStartEpoch = g.startEpoch;
    }
    mergePool(confPool, fresh, CONF_POOL_MAX, now);
  }

  // Buffered, yielding reader: far fewer TLS reads than byte-at-a-time, and lets IDLE0 run.
  struct BufferedClientReader {
    WiFiClient& c;
    int remaining;
    uint8_t buf[2048];
    size_t pos = 0, len = 0;
    uint32_t lastYield = 0;
    BufferedClientReader(WiFiClient& s, int total) : c(s), remaining(total) {}
    bool refill() {
      if (remaining == 0) return false;
      kickNetWatchdog();
      uint32_t deadline = millis() + 10000;
      while ((int32_t)(millis() - deadline) < 0) {
        if (millis() - lastYield >= 50) {
          vTaskDelay(1);
          lastYield = millis();
        }
        int avail = c.available();
        if (avail > 0) {
          size_t want = min((size_t)avail, sizeof(buf));
          if (remaining > 0) want = min(want, (size_t)remaining);
          // Stream::readBytes calls timedRead once per byte on Arduino-ESP32.
          // The virtual buffer overload reads a block directly from mbedTLS.
          int n = c.read(buf, want);
          if (n > 0) {
            pos = 0;
            len = (size_t)n;
            if (remaining > 0) remaining -= n;
            return true;
          }
        }
        if (!c.connected()) return false;
        vTaskDelay(1);
        lastYield = millis();
      }
      return false;
    }
    int read() {
      if (pos >= len && !refill()) return -1;
      return buf[pos++];
    }
    size_t readBytes(char* dst, size_t n) {
      size_t got = 0;
      while (got < n) {
        if (pos >= len && !refill()) break;
        size_t k = min(n - got, len - pos);
        memcpy(dst + got, buf + pos, k);
        pos += k;
        got += k;
      }
      return got;
    }
    // Drain trailing bytes so a keep-alive HTTP/1.1 socket stays aligned for the next request.
    bool drainRemaining(size_t maxBytes = 128) {
      if (remaining < 0) return false;
      size_t unread = (len - pos) + (size_t)remaining;
      if (unread > maxBytes) return false;
      pos = len;
      while (remaining > 0) {
        if (!refill()) return false;
        pos = len;
      }
      return remaining == 0 && pos >= len;
    }
  };

  // Fallback HTTP/1.0 stream-parser if HTTP/1.1 keep-alive cannot decode a response.
  bool httpGetJsonHttp10(const String& url, JsonDocument& doc, JsonDocument& filter,
                       const std::function<void(JsonVariantConst)>& visit = {}, bool golf = false) {
    kickNetWatchdog();
    if (WiFi.status() != WL_CONNECTED) return false;
    // Let Core 1 finish a settings save before the next request.
    if (scoresPaused()) return false;
    if (memoryPressure || consecHttpFails >= 3) return false;
    resetConnection();
    if (!canHandshake()) {
      logf("low heap (%u/%u), skip %s", (unsigned)ESP.getFreeHeap(), (unsigned)largestDataBlock(), url.c_str());
      return false;
    }
    TlsBusyGuard tlsGuard(this);
    WiFiClientSecure client;
    client.setCACert(FEED_CA);
    client.setHandshakeTimeout(10);
    HTTPClient http;
    http.useHTTP10(true);
    http.setTimeout(10000);
    http.setConnectTimeout(8000);
    if (!http.begin(client, url)) {
      consecHttpFails++;
      return false;
    }
    http.addHeader("User-Agent", "Mozilla/5.0 ESP32Scoreboard");
    http.addHeader("Accept-Encoding", "identity");
    vTaskDelay(pdMS_TO_TICKS(5));
    int code = http.GET();
    if (code > 0) app().lastTransportOk = millis();
    vTaskDelay(pdMS_TO_TICKS(5));
    if (code != 200) {
      if (code <= 0) transportError(client);
      logf("HTTP %d heap=%u max=%u for %s", code, (unsigned)ESP.getFreeHeap(), (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT), url.c_str());
      client.stop();
      http.end();
      consecHttpFails++;
      vTaskDelay(pdMS_TO_TICKS(100));
      return false;
    }
    BufferedClientReader reader(http.getStream(), http.getSize());
    DeserializationError e;
    if (golf) {
      Golf::LeadersReader<BufferedClientReader> leaders(reader);
      e = readBoardEvents(leaders, doc, filter, visit);
    } else if (visit) e = readBoardEvents(reader, doc, filter, visit);
    else e = deserializeJson(doc, reader, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(24));
    client.stop();
    http.end();
    // Give lwIP time to reclaim TCP pbufs/PCBs and let Core 1 WebServer serve requests without EAGAIN contention.
    vTaskDelay(pdMS_TO_TICKS(100));
    if (e) {
      logf("JSON err %s for %s", e.c_str(), url.c_str());
      consecHttpFails++;
      return false;
    }
    consecHttpFails = 0;
    return true;
  }

  // HTTP/1.1 keep-alive stream-parser for full scoreboards, team endpoints and golf feeds.
  // Reuses one TLS session across the sweep (decoding chunked transfer encoding with zero heap)
  // and falls back to HTTP/1.0 if keep-alive fails.
  bool httpGetJsonKeepAlive(const String& url, JsonDocument& doc, JsonDocument& filter,
                            const std::function<void(JsonVariantConst)>& visit = {}, bool golf = false) {
    kickNetWatchdog();
    if (WiFi.status() != WL_CONNECTED) return false;
    if (scoresPaused()) return false;
    if (memoryPressure || consecHttpFails >= 3) return false;
    TlsBusyGuard tlsGuard(this);
    for (int attempt = 0; attempt < 2; attempt++) {
      const bool wasConnected = fastClient.connected();
      if (memoryPressure || (!wasConnected && !canHandshake())) {
        logf("low heap (%u/%u), skip %s", (unsigned)ESP.getFreeHeap(), (unsigned)largestDataBlock(), url.c_str());
        return false;
      }
      fastHttp.useHTTP10(false);
      fastHttp.setReuse(true);
      fastHttp.setTimeout(10000);
      fastHttp.setConnectTimeout(8000);
      if (!fastHttp.begin(fastClient, url)) {
        resetConnection();
        continue;
      }
      fastHttp.addHeader("User-Agent", "Mozilla/5.0 ESP32Scoreboard");
      fastHttp.addHeader("Accept-Encoding", "identity");
      vTaskDelay(1);
      int code = fastHttp.GET();
      if (code > 0) app().lastTransportOk = millis();
      if (code <= 0) {
        if (!wasConnected || attempt > 0) transportError(fastClient);
        resetConnection();
        if (memoryPressure) return false;
        if (wasConnected && attempt == 0) continue;  // Transparent retry after idle keep-alive close.
        logf("HTTP %d heap=%u max=%u for %s", code, (unsigned)ESP.getFreeHeap(),
             (unsigned)largestDataBlock(), url.c_str());
        consecHttpFails++;
        vTaskDelay(pdMS_TO_TICKS(100));
        return false;
      }
      if (code != 200) {
        logf("HTTP %d heap=%u max=%u for %s", code, (unsigned)ESP.getFreeHeap(),
             (unsigned)largestDataBlock(), url.c_str());
        resetConnection();
        consecHttpFails++;
        vTaskDelay(pdMS_TO_TICKS(100));
        return false;
      }
      int sz = fastHttp.getSize();
      const bool chunked = fastHttp.header("Transfer-Encoding").equalsIgnoreCase("chunked");
      BufferedClientReader reader(fastHttp.getStream(), chunked ? -1 : sz);
      DeserializationError e;
      bool cleanStream = false;
      if (chunked) {
        ChunkedReader<BufferedClientReader> decoded(reader);
        if (golf) {
          Golf::LeadersReader<ChunkedReader<BufferedClientReader>> leaders(decoded);
          e = readBoardEvents(leaders, doc, filter, visit);
        } else if (visit) {
          e = readBoardEvents(decoded, doc, filter, visit);
        } else {
          e = deserializeJson(doc, decoded, DeserializationOption::Filter(filter),
                              DeserializationOption::NestingLimit(24));
        }
        cleanStream = !e && decoded.drain(65536) && reader.pos >= reader.len;
      } else {
        if (golf) {
          Golf::LeadersReader<BufferedClientReader> leaders(reader);
          e = readBoardEvents(leaders, doc, filter, visit);
        } else if (visit) {
          e = readBoardEvents(reader, doc, filter, visit);
        } else {
          e = deserializeJson(doc, reader, DeserializationOption::Filter(filter),
                              DeserializationOption::NestingLimit(24));
        }
        cleanStream = !e && sz >= 0 && reader.drainRemaining(65536);
      }
      if (!cleanStream || !fastClient.connected() || ESP.getFreeHeap() < 58000 || app().queueWaiting) {
        resetConnection();
        vTaskDelay(pdMS_TO_TICKS(100));
      } else {
        fastHttp.end();  // Stream cleanly drained; reuse TLS socket for next request!
        vTaskDelay(1);
      }
      if (e) {
        logf("JSON err %s for %s", e.c_str(), url.c_str());
        consecHttpFails++;
        return false;
      }
      consecHttpFails = 0;
      return true;
    }
    return httpGetJsonHttp10(url, doc, filter, visit, golf);
  }

  // HTTP/1.1 keep-alive for small single-event and team JSON.
  bool httpGetSmallJson(const String& url, JsonDocument& doc, JsonDocument& filter) {
    kickNetWatchdog();
    if (WiFi.status() != WL_CONNECTED) return false;
    if (scoresPaused()) return false;
    TlsBusyGuard tlsGuard(this);
    for (int attempt = 0; attempt < 2; attempt++) {
      const bool wasConnected = fastClient.connected();
      if (memoryPressure || (!wasConnected && !canHandshake())) {
        logf("low heap fast skip (%u/%u)", (unsigned)ESP.getFreeHeap(), (unsigned)largestDataBlock());
        return false;
      }
      fastHttp.useHTTP10(false);
      fastHttp.setReuse(true);
      fastHttp.setTimeout(6000);
      fastHttp.setConnectTimeout(6000);
      if (!fastHttp.begin(fastClient, url)) {
        resetConnection();
        continue;
      }
      fastHttp.addHeader("User-Agent", "Mozilla/5.0 ESP32Scoreboard");
      fastHttp.addHeader("Accept-Encoding", "identity");
      // NOTE: Do NOT add a duplicate "Connection: keep-alive" header — HTTPClient::sendHeader adds it automatically!
      vTaskDelay(pdMS_TO_TICKS(2));
      int code = fastHttp.GET();
      if (code > 0) app().lastTransportOk = millis();
      if (code <= 0) {
        if (!wasConnected || attempt > 0) transportError(fastClient);
        resetConnection();
        if (memoryPressure) return false;
        continue;
      }
      if (code != 200) {
        logf("Fast HTTP %d for %s", code, url.c_str());
        resetConnection();
        return false;
      }
      int sz = fastHttp.getSize();
      const bool chunked = fastHttp.header("Transfer-Encoding").equalsIgnoreCase("chunked");
      if (sz <= 0 && !chunked) {
        resetConnection();
        return httpGetJsonHttp10(url, doc, filter);
      }
      BufferedClientReader reader(fastHttp.getStream(), chunked ? -1 : sz);
      DeserializationError e;
      bool cleanStream = false;
      if (chunked) {
        ChunkedReader<BufferedClientReader> decoded(reader);
        e = deserializeJson(doc, decoded, DeserializationOption::Filter(filter),
                            DeserializationOption::NestingLimit(24));
        cleanStream = !e && decoded.drain(8192) && reader.pos >= reader.len;
      } else {
        e = deserializeJson(doc, reader, DeserializationOption::Filter(filter),
                            DeserializationOption::NestingLimit(24));
        cleanStream = !e && reader.drainRemaining(1024);
      }
      if (!cleanStream) {
        resetConnection();
      } else {
        fastHttp.end();  // Safe: stream fully drained, keeps TLS socket open for next tick!
      }
      if (e) {
        logf("Fast JSON err %s for %s", e.c_str(), url.c_str());
        return false;
      }
      return true;
    }
    return httpGetJsonHttp10(url, doc, filter);
  }

  bool httpGetJson(const String& url, JsonDocument& doc, JsonDocument& filter,
                       const std::function<void(JsonVariantConst)>& visit = {}, bool golf = false) {
    // Yield between full-sweep requests without overlapping any TLS contexts.
    if (serviceFocus && !consecHttpFails) serviceFocus();
    bool ok = httpGetJsonKeepAlive(url, doc, filter, visit, golf);
    if (!ok) partial = true;
    return ok;
  }

  static void buildEventFilter(JsonObject ev, LeagueId lg) {
    ev["id"] = true;
    ev["date"] = true;
    ev["season"]["type"] = true;
    JsonObject c = ev["competitions"][0].to<JsonObject>();
    c["notes"][0]["headline"] = true;
    JsonObject st = c["status"].to<JsonObject>();
    st["clock"] = true;
    st["displayClock"] = true;
    st["period"] = true;
    st["type"]["name"] = true;
    st["type"]["state"] = true;
    st["type"]["shortDetail"] = true;
    JsonObject co = c["competitors"][0].to<JsonObject>();
    co["homeAway"] = true;
    co["score"] = true;
    co["curatedRank"]["current"] = true;
    co["team"]["id"] = true;
    co["team"]["abbreviation"] = true;
    co["team"]["conferenceId"] = true;
    co["team"]["color"] = true;
    co["team"]["alternateColor"] = true;
    c["broadcasts"][0]["names"] = true;
    c["geoBroadcasts"][0]["media"]["shortName"] = true;
    c["situation"]["possession"] = true;
    if (lg == L_NFL || lg == L_CFB) c["situation"]["down"] = true;
    if (lg == L_NHL) c["situation"]["lastPlay"]["text"] = true;
    c["situation"]["lastPlay"]["id"] = true;
    c["situation"]["lastPlay"]["type"]["text"] = true;
    c["situation"]["lastPlay"]["probability"]["secondsLeft"] = true;
  }

  static bool parseEvent(JsonVariantConst ev, LeagueId lg, GameInfo& g, time_t now) {
    using namespace SportsUtil;
    JsonVariantConst comp = ev["competitions"][0];
    if (comp.isNull()) return false;
    g = GameInfo();
    g.league = lg;
    g.observedMs = millis();
    copyStr(g.eventId, sizeof(g.eventId), ev["id"] | "");
    snprintf(g.key, sizeof(g.key), "%d:%s", (int)lg, g.eventId);
    g.startEpoch = parseIso(ev["date"] | "");
    const char* tname = comp["status"]["type"]["name"] | "";
    const char* tstate = comp["status"]["type"]["state"] | "";
    // Missing status must never turn an incomplete schedule entry into a live score.
    if (!isDigitsOnly(g.eventId) || (!strEq(tstate, "in") && !strEq(tstate, "pre") && !strEq(tstate, "post")))
      return false;
    String name = tname;
    if (name.indexOf("POSTPONED") >= 0 || name.indexOf("CANCEL") >= 0 || name.indexOf("SUSPENDED") >= 0 ||
        name.indexOf("FORFEIT") >= 0)
      return false;
    int period = comp["status"]["period"] | 0;
    g.period = period;
    if (lg != L_MLB && (comp["status"]["clock"].is<float>() || comp["status"]["clock"].is<int>())) {
      const float seconds = comp["status"]["clock"].as<float>();
      g.clockSec = (int)roundf(seconds);
      // A live fraction of a second must never qualify as a basketball horn.
      if (basketballLeague(lg) && seconds > 0 && !g.clockSec) g.clockSec = 1;
    }
    const char* clockRaw = comp["status"]["displayClock"] | "";
    String shortDetail = comp["status"]["type"]["shortDetail"] | "";
    bool haveAway = false, haveHome = false;
    for (JsonVariantConst c : comp["competitors"].as<JsonArrayConst>()) {
      const char* ha = c["homeAway"] | "";
      const char* id = c["team"]["id"] | "";
      const char* ab = c["team"]["abbreviation"] | "?";
      uint16_t confId = (uint16_t)atoi(c["team"]["conferenceId"] | "0");
      int sc = scoreOf(c["score"]);
      if (sc < 0) {
        if (strEq(tstate, "in")) return false;
        sc = 0;  // Scheduled events can omit both scores.
      }
      int rk = c["curatedRank"]["current"] | 99;
      if (rk > 25 || rk < 1) rk = 0;
      const auto colors = teamLedColors(lg, id, c["team"]["color"] | "", c["team"]["alternateColor"] | "");
      if (strcmp(ha, "home") == 0) {
        copyStr(g.homeId, sizeof(g.homeId), id);
        copyStr(g.homeAbbr, sizeof(g.homeAbbr), ab);
        g.homeConfId = confId;
        g.homeScore = sc; g.homeRank = rk; g.homeColor = colors.primary;
        g.homeSecondary = colors.secondary; haveHome = true;
      } else {
        copyStr(g.awayId, sizeof(g.awayId), id);
        copyStr(g.awayAbbr, sizeof(g.awayAbbr), ab);
        g.awayConfId = confId;
        g.awayScore = sc; g.awayRank = rk; g.awayColor = colors.primary;
        g.awaySecondary = colors.secondary; haveAway = true;
      }
    }
    if (!haveAway || !haveHome) return false;
    const char* poss = comp["situation"]["possession"] | "";
    if (*poss) g.possessionSide = strEq(poss, g.awayId) ? 1 : (strEq(poss, g.homeId) ? 2 : 0);
    const char* playId = comp["situation"]["lastPlay"]["id"] | "";
    if (strlen(playId) < sizeof(g.lastPlayId)) copyStr(g.lastPlayId, sizeof(g.lastPlayId), playId);
    const char* lpType = comp["situation"]["lastPlay"]["type"]["text"] | "";
    if (supportsTimeoutRotation(lg)) {
      g.timeoutPlay = timeoutPlayFor(lg, lpType, comp["situation"]["lastPlay"]["text"] | "",
                                     comp["situation"]["down"] | 0);
    }
    const char* bn = comp["broadcasts"][0]["names"][0] | (const char*)nullptr;
    if (!bn || !*bn) bn = comp["geoBroadcasts"][0]["media"]["shortName"] | "";
    copyStr(g.broadcast, sizeof(g.broadcast), normalizeBroadcast(bn).c_str());
    int seasonType = ev["season"]["type"] | 2;
    bool so = lg == L_NHL && shootout(period, seasonType, shortDetail.c_str());
    const char* noteHeadline = comp["notes"][0]["headline"] | "";
    g.isPowerConf = isPowerConfGame(g);
    g.isPrimetime = isMarqueeGame(g, seasonType, noteHeadline);
    g.isSpotlight = isSpotlightGame(g, seasonType);

    if (strcmp(tstate, "pre") == 0) {
      g.state = GS_PRE;
      copyStr(g.statusText, sizeof(g.statusText), formatStart(g.startEpoch, now).c_str());
    } else if (strcmp(tstate, "post") == 0) {
      g.state = GS_FINAL;
      int reg = regulationPeriods(lg);
      if (so) copyStr(g.statusText, sizeof(g.statusText), "FINAL/SO");
      else if (lg != L_MLB && period > reg) {
        int ot = period - reg;
        if (ot == 1) copyStr(g.statusText, sizeof(g.statusText), "FINAL/OT");
        else snprintf(g.statusText, sizeof(g.statusText), "FINAL/%dOT", ot);
      } else {
        copyStr(g.statusText, sizeof(g.statusText), "FINAL");
      }
    } else {
      g.state = GS_LIVE;
      copyStr(g.clockText, sizeof(g.clockText), clockRaw);
      int lpSecLeft = -1;
      JsonVariantConst sl = comp["situation"]["lastPlay"]["probability"]["secondsLeft"];
      if (sl.is<int>() || sl.is<float>()) lpSecLeft = (int)roundf(sl.as<float>());
      bool isBreakName = name.indexOf("HALFTIME") >= 0 || name.indexOf("END_PERIOD") >= 0;
      bool isDelay = name.indexOf("DELAY") >= 0;
      bool isEndPlay = strncmp(lpType, "End ", 4) == 0;
      bool isAdminPlay = isEndPlay || g.timeoutPlay == TimeoutPlay::EndPeriod;
      bool isZeroBreak = isZeroClockIntermission(g, regulationPeriods(lg), isDelay, isEndPlay, shortDetail);
      int playPeriod = 0, playClock = -1;
      // A genuine play can also precede the first clock tick in the status feed.
      bool opening = !isBreakName && !isZeroBreak && quarterOpeningClock(g);
      if (!isDelay && !isAdminPlay &&
          resolveFootballPlayClock(lg, opening ? period - 1 : period, opening || isBreakName || g.clockSec == 0,
                                   lpSecLeft, playPeriod, playClock)) {
        g.period = playPeriod;
        g.clockSec = playClock;
        snprintf(g.clockText, sizeof(g.clockText), "%d:%02d", playClock / 60, playClock % 60);
        snprintf(g.statusText, sizeof(g.statusText), "%s %s", periodLabel(lg, playPeriod, so).c_str(), g.clockText);
        if (isTimeoutPlayType(lpType)) g.inTimeout = true;
      } else if (name.indexOf("HALFTIME") >= 0 ||
                 (isZeroBreak && lg != L_NHL && period == (lg == L_CBB ? 1 : 2))) {
        g.state = GS_BREAK;
        g.isHalftime = true;
        copyStr(g.statusText, sizeof(g.statusText), "HALF");
      } else if (name.indexOf("END_PERIOD") >= 0 || isZeroBreak) {
        g.state = GS_BREAK;
        snprintf(g.statusText, sizeof(g.statusText), "END %s", periodLabel(lg, period, so).c_str());
      } else if (isDelay) {
        g.state = GS_BREAK;
        copyStr(g.statusText, sizeof(g.statusText), "DELAY");
      } else if (lg == L_MLB) {
        shortDetail.toUpperCase();
        if (shortDetail.startsWith("MID ") || shortDetail.startsWith("MIDDLE ") ||
            shortDetail.startsWith("END ") || name.indexOf("MIDDLE") >= 0 ||
            name.indexOf("END_INNING") >= 0) g.state = GS_BREAK;
        copyStr(g.statusText, sizeof(g.statusText), shortDetail.substring(0, 10).c_str());
      } else {
        snprintf(g.statusText, sizeof(g.statusText), "%s %s", periodLabel(lg, period, so).c_str(), g.clockText);
        // Explicit TV/official/team timeout detection from ESPN's lastPlay.
        if (isTimeoutPlayType(lpType)) g.inTimeout = true;
      }
    }
    computeDramaFlags(g);
    return true;
  }

  static void applyLiveTracking(GameInfo& g, const GameInfo* old, uint32_t nowMs) {
    if (!old) {
      g.lastClockChangeMs = nowMs;
      return;
    }
    g.lastScoreChangeMs = old->lastScoreChangeMs;
    g.lastClockChangeMs = old->lastClockChangeMs ? old->lastClockChangeMs : nowMs;
    g.lastFastPollMs = old->lastFastPollMs;
    g.wentFinalMs = old->wentFinalMs;
    g.scoredSide = old->scoredSide;

    // Record exact moment a live game finishes so RotationEngine can dwell longer on fresh finals.
    if ((old->state == GS_LIVE || old->state == GS_BREAK) && g.state == GS_FINAL && g.wentFinalMs == 0) {
      g.wentFinalMs = nowMs ? nowMs : 1;
    }

    if (g.league == L_PGA) return;
    // Only flash when a team's score increases (never on downward replay corrections).
    bool scoreIncreased = (old->state != GS_PRE) && (g.awayScore > old->awayScore || g.homeScore > old->homeScore);
    if (scoreIncreased) {
      g.lastScoreChangeMs = nowMs;
      g.scoredSide = (g.awayScore > old->awayScore) ? 1 : 2;
    }

    if (g.state == GS_LIVE) {
      bool clockMoved = !strEmpty(g.clockText) && !strEq(g.clockText, old->clockText);
      bool playChanged = !strEmpty(g.lastPlayId) && !strEq(g.lastPlayId, old->lastPlayId);
      const bool resetZero = basketballPeriodExpired(g) && !sameBasketballZero(*old, g);
      if (scoreIncreased || clockMoved || (playChanged && !g.inTimeout) || resetZero) {
        g.lastClockChangeMs = nowMs;
        // If clock actively moved since last poll, clear explicit timeout flag.
        if (clockMoved) g.inTimeout = false;
      } else if (!strEmpty(g.clockText) && (nowMs - g.lastClockChangeMs >= 60000UL)) {
        // Time-based soft stoppage detection (60s unchanged clock -> timeout/commercial break).
        // This soft hint alone must never switch away from a favorite.
        g.inTimeout = true;
      }
    } else {
      g.inTimeout = false;
    }
  }

  int computePriority(const GameInfo& g) const {
    using namespace SportsUtil;
    const LeagueInfo& li = leagueInfo(g.league);
    bool ranked = g.awayRank || g.homeRank;
    bool nat = isNationalBroadcast(g.broadcast);
    bool live = (g.state == GS_LIVE || g.state == GS_BREAK);
    int p = 0;
    if (live) p += 1000;
    if (g.state == GS_LIVE) p += 50;
    if (g.state == GS_LIVE && !g.inTimeout) p += 20;
    if (rules.top(g)) p += live ? 1600 : 600;
    else if (rules.marquee(g)) p += live ? 450 : 180;
    else if (rules.spotlight(g)) p += live ? 280 : 110;
    // Non-Power-4/5 unranked non-national-TV college games always rank below primary
    // live games (even blowouts) while still ordering close mid-majors ahead of others.
    if (li.college && !isPrimaryCollegeGame(g, nat)) p -= 500;
    // A league can retain coverage, scores and rankings without promotion.
    if (!rules.boost[g.league] && !rules.top(g)) return p;
    if (g.isCrunchTime) p += 320;
    if (g.isUpsetAlert) p += 260;
    if (g.awayRank && g.homeRank) p += 200;
    else if (ranked) p += 120;
    if (g.isPreferredConf) p += 95;
    if (g.isPowerConf) p += 40;
    if (!li.college) p += 80;
    else if (nat) p += 50;
    if (g.state == GS_FINAL) p += g.isFavorite ? 60 : 30;
    // Demote late non-featured blowouts so close games rise naturally.
    if (g.state == GS_LIVE && !rules.featured(g) && g.league != L_MLB) {
      int diff = abs(g.awayScore - g.homeScore);
      int reg = regulationPeriods(g.league);
      if ((g.league == L_NFL || g.league == L_CFB) && g.period >= 4 && diff >= 24) p -= 180;
      else if ((g.league == L_CBB || g.league == L_WCBB || g.league == L_WNBA || g.league == L_NBA) &&
               g.period >= reg && diff >= 20)
        p -= 180;
    }
    return p;
  }

  static bool teamMatches(const FavoriteTeam& f, const GameInfo& g) {
    return g.league != L_PGA && f.league == g.league && (f.teamId == g.awayId || f.teamId == g.homeId);
  }

  static bool matchesAnyFavorite(const Settings& s, const GameInfo& g) {
    for (const auto& f : s.favorites)
      if (teamMatches(f, g)) return true;
    return false;
  }

  FavCache& favoriteCache(const FavoriteTeam& f) {
    char key[16];
    snprintf(key, sizeof(key), "%d:%s", (int)f.league, f.teamId.c_str());
    for (auto& c : favCache)
      if (strEq(c.key, key)) return c;
    favCache.emplace_back();
    copyStr(favCache.back().key, sizeof(key), key);
    return favCache.back();
  }

  // Restore cached college conference groupIds from NVS so cold boot skips /teams/{id} lookups.
  void loadFavoriteGroups(const String& encoded, const std::vector<FavoriteTeam>& favorites) {
    if (!encoded.length() || favorites.empty()) return;
    favCache.reserve(favorites.size());
    int pos = 0;
    const int len = encoded.length();
    while (pos < len) {
      int comma = encoded.indexOf(',', pos);
      if (comma < 0) comma = len;
      int eq = encoded.indexOf('=', pos);
      if (eq > pos && eq < comma) {
        String key = encoded.substring(pos, eq);
        String gid = encoded.substring(eq + 1, comma);
        if (SportsUtil::isDigitsOnly(gid) && gid.length() < sizeof(FavCache::groupId)) {
          for (const auto& f : favorites) {
            if (!leagueInfo(f.league).college) continue;
            char expected[16];
            snprintf(expected, sizeof(expected), "%d:%s", (int)f.league, f.teamId.c_str());
            if (key == expected) {
              auto& fc = favoriteCache(f);
              if (!fc.groupId[0]) copyStr(fc.groupId, sizeof(fc.groupId), gid.c_str());
              break;
            }
          }
        }
      }
      pos = comma + 1;
    }
  }

  String exportFavoriteGroups(const std::vector<FavoriteTeam>& favorites) const {
    String out;
    for (const auto& f : favorites) {
      if (!leagueInfo(f.league).college) continue;
      char expected[16];
      snprintf(expected, sizeof(expected), "%d:%s", (int)f.league, f.teamId.c_str());
      for (const auto& fc : favCache) {
        if (!strEq(fc.key, expected) || !SportsUtil::isDigitsOnly(fc.groupId)) continue;
        if (out.length()) out += ',';
        out += expected;
        out += '=';
        out += fc.groupId;
        break;
      }
    }
    return out;
  }

  bool fetchTeamInfo(const FavoriteTeam& f, FavCache& fc, time_t now, bool boot = false) {
    JsonDocument filter;
    filter["team"]["groups"]["id"] = true;
    {
      JsonObject o = filter["team"]["nextEvent"][0].to<JsonObject>();
      buildEventFilter(o, f.league);
    }
    JsonDocument doc;
    String url = String("https://site.api.espn.com/apis/site/v2/sports/") + leagueInfo(f.league).path +
                 "/teams/" + f.teamId;
    if (boot) {
      if (!httpGetSmallJson(url, doc, filter)) return false;
    } else if (!httpGetJson(url, doc, filter)) return false;
    String gid = doc["team"]["groups"]["id"].as<String>();
    if (SportsUtil::isDigitsOnly(gid) && !strEq(fc.groupId, gid.c_str())) {
      copyStr(fc.groupId, sizeof(fc.groupId), gid.c_str());
      favGroupsDirty = true;
    }
    fc.at = millis();
    fc.nextStartEpoch = 0;
    std::vector<GameInfo> fresh;
    for (JsonVariantConst ev : doc["team"]["nextEvent"].as<JsonArrayConst>()) {
      GameInfo g;
      if (!parseEvent(ev, f.league, g, now)) continue;
      g.isFavorite = true;
      g.priority = computePriority(g);
      if (g.state != GS_FINAL && g.startEpoch > 0 && (fc.nextStartEpoch == 0 || g.startEpoch < fc.nextStartEpoch))
        fc.nextStartEpoch = g.startEpoch;
      fresh.push_back(g);
    }
    mergePool(favPool, fresh, FAV_POOL_MAX, now);
    return true;
  }

  // Returns indices of focus live games eligible for ultra-fast single-event polling:
  // pinned live game, live favorite teams, live marquee games, and live spotlight games.
  std::vector<int> getFocusLiveIndices(const std::vector<GameInfo>& games, const char* pinnedKey = nullptr) {
    std::vector<int> feat;
    // Keep higher focus tiers current through intermissions while letting lower tiers wait
    // for the normal sweep when a higher tier has exclusive screen time.
    const bool topLive = std::any_of(games.begin(), games.end(), [&](const GameInfo& g) {
      return g.state == GS_LIVE && !g.finalPending && rules.top(g);
    });
    const bool marqueeLive = !topLive && std::any_of(games.begin(), games.end(), [&](const GameInfo& g) {
      return g.state == GS_LIVE && !g.finalPending && rules.marquee(g);
    });
    for (int i = 0; i < (int)games.size(); i++) {
      const auto& g = games[i];
      // A golf tournament can exceed 1 MB, even when pinned. Keep it on the
      // streaming sweep, never the fast two-team event endpoint.
      if (g.league == L_PGA || g.finalPending || (g.state != GS_LIVE && g.state != GS_BREAK)) continue;
      if (!SportsUtil::isDigitsOnly(g.eventId)) continue;
      bool pinned = pinnedKey && pinnedKey[0] && strEq(g.key, pinnedKey);
      const bool tierEligible = topLive ? rules.top(g)
                                        : (marqueeLive ? (rules.top(g) || rules.marquee(g)) : rules.featured(g));
      if (!pinned && !tierEligible) continue;
      // Fast updates can reorder games between full sweeps. Keep higher-ranked focus
      // games ahead of lower candidates before applying the four-game cap.
      auto pos = feat.end();
      while (pos != feat.begin() && rules.rank(games[*(pos - 1)]) < rules.rank(g)) --pos;
      feat.insert(pos, i);
    }
    if (feat.empty()) {
      const int last = loneIntermission(games);
      if (last >= 0 && SportsUtil::isDigitsOnly(games[last].eventId)) feat.push_back(last);
    }
    prioritizePin(feat, games, pinnedKey);
    return feat;
  }

  // Ultra-fast single-event refresh (~8-14 KB per game over reused TLS, ESPN Cache-Control: max-age=1).
  // The caller already selected and ordered these games on the public board.
  // Filtering the raw subset again can lose a restart waiting in broadcast sync.
  bool pollFastFocus(std::vector<GameInfo>& games, bool& anyStateChanged) {
    anyStateChanged = false;
    time_t now = time(nullptr);
    if (now < MIN_VALID_EPOCH) return false;
    int okCount = 0;
    for (size_t idx = 0; idx < games.size() && idx < MAX_FOCUS_GAMES; ++idx) {
      if (memoryPressure) break;
      GameInfo old = games[idx];
      if (old.league == L_PGA || !SportsUtil::isDigitsOnly(old.eventId) || !inLiveSlate(old)) continue;
      JsonDocument filter;
      buildEventFilter(filter.to<JsonObject>(), old.league);
      JsonDocument doc;
      String url = String("https://site.api.espn.com/apis/site/v2/sports/") + leagueInfo(old.league).path +
                   "/scoreboard/" + old.eventId;
      uint32_t t0 = millis();
      if (!httpGetSmallJson(url, doc, filter)) continue;
      GameInfo fresh;
      if (!parseEvent(doc.as<JsonVariantConst>(), old.league, fresh, now) || !strEq(fresh.key, old.key)) continue;
      uint32_t nowMs = millis();
      normalizeQuarterBreak(old, fresh);
      // Filter 1-poll ESPN CDN edge-node glitches; accept genuine replay/clock adjustments on 2nd consecutive poll.
      if (holdRegression(old, fresh)) {
        games[idx].regressStrikes = 1;
        games[idx].observedMs = fresh.observedMs;
        logf("fast ignore stale %s@%s %d-%d %s (cur %d-%d %s)", fresh.awayAbbr, fresh.homeAbbr,
             fresh.awayScore, fresh.homeScore, fresh.statusText,
             old.awayScore, old.homeScore, old.statusText);
        continue;
      }
      okCount++;
      logf("fast %s@%s %d-%d %s (%lums) heap=%u max=%u", fresh.awayAbbr, fresh.homeAbbr,
           fresh.awayScore, fresh.homeScore, fresh.statusText, (unsigned long)(nowMs - t0),
           (unsigned)ESP.getFreeHeap(), (unsigned)largestDataBlock());
      fresh.isFavorite = old.isFavorite;
      fresh.isPreferredConf = old.isPreferredConf;
      if (old.isPowerConf) fresh.isPowerConf = true;
      if (!fresh.awayConfId) fresh.awayConfId = old.awayConfId;
      if (!fresh.homeConfId) fresh.homeConfId = old.homeConfId;
      if (strEmpty(fresh.broadcast) && !strEmpty(old.broadcast)) {
        copyStr(fresh.broadcast, sizeof(fresh.broadcast), old.broadcast);
      }
      if (old.isPrimetime) fresh.isPrimetime = true;
      if (old.isSpotlight) fresh.isSpotlight = true;
      SportsUtil::computeDramaFlags(fresh);
      applyLiveTracking(fresh, &old, nowMs);
      fresh.lastFastPollMs = nowMs;
      fresh.regressStrikes = 0;
      fresh.priority = computePriority(fresh);

      if (fresh.state != old.state) anyStateChanged = true;
      games[idx] = fresh;
      // The caller publishes focus changes to app().games. Update the pooled copies here.
      for (auto& tcGame : todayCache[fresh.league].games) {
        if (strEq(tcGame.key, fresh.key)) {
          tcGame = fresh;
          break;
        }
      }
      for (auto& cp : confPool) {
        if (strEq(cp.key, fresh.key)) { cp = fresh; break; }
      }
      for (auto& fp : favPool) {
        if (strEq(fp.key, fresh.key)) { fp = fresh; break; }
      }
    }
    if (okCount > 0) {
      lastError = "";
      lastFetchMs = millis();
      return true;
    }
    return false;
  }

  // Only between sweeps: poll holds pointers into these caches. Reclaim
  // them before the next focus request, even during the full-sweep backoff.
  void releaseFeedCaches() {
    resetConnection();
    invalidateSchedule();
    for (auto& cache : todayCache) cache = DayCache();
    std::vector<GameInfo>().swap(favPool);
    memoryPressure = false;
    logf("TLS recovery released caches dataBlock=%u", (unsigned)largestDataBlock());
  }

  void recoverMemory() {
    if (memoryPressure) releaseFeedCaches();
  }

  bool poll(const Settings& s, std::vector<GameInfo>& out, bool fastBoot = false, bool liveLeaguesOnly = false,
            const RecapHistory* history = nullptr) {
    using namespace SportsUtil;
    rules = s.gamePriority;
    if (ESP.getFreeHeap() < 58000) resetConnection();
    out.clear();
    consecHttpFails = 0;
    hadFreshData = partial = bootComplete = todayFastChecked = refillSoon = false;
    if (!hasEnabledLeague(s)) {
      invalidateSchedule();
      for (auto& cache : todayCache) cache = DayCache();
      resetConnection();
      lastError = "";
      return true;
    }
    if (ESP.getFreeHeap() < 82000 || largestDataBlock() < 55000) freeSecondaryCaches();
    time_t now = time(nullptr);
    if (now < MIN_VALID_EPOCH) {
      lastError = "waiting for time sync";
      return false;
    }
    struct tm tt;
    localtime_r(&now, &tt);
    tm ty = adjacentDay(tt, -1), ttm = adjacentDay(tt, 1);
    char dToday[12], dYest[12], dTom[12];
    snprintf(dToday, sizeof(dToday), "%04d%02d%02d", tt.tm_year + 1900, tt.tm_mon + 1, tt.tm_mday);
    snprintf(dYest, sizeof(dYest), "%04d%02d%02d", ty.tm_year + 1900, ty.tm_mon + 1, ty.tm_mday);
    snprintf(dTom, sizeof(dTom), "%04d%02d%02d", ttm.tm_year + 1900, ttm.tm_mon + 1, ttm.tm_mday);

    int okCount = 0;
    uint32_t nowMs = millis();
    ScoreboardDay day;
    day.update(now);
    bool overnight = false;

    // Snapshot currently live/break/fresh-final keys and active pin so live sweeps
    // can skip storing old finals & upcoming games without dropping a game that just went final.
    char pinnedKey[18] = "";
    char activeKey[sizeof(GameInfo::key)] = "";
    struct KeyBuf { char k[sizeof(GameInfo::key)]; };
    std::vector<KeyBuf> trackedLiveKeys;
    {
      LockGuard lock;
      overnight = continuingEvening(app().games, day, tt);
      copyStr(pinnedKey, sizeof(pinnedKey), app().pinnedGameKey);
      copyStr(activeKey, sizeof(activeKey), app().activeGameKey);
      trackedLiveKeys.reserve(app().games.size());
      for (const auto& gm : app().games) {
        if (gm.state == GS_LIVE || gm.state == GS_BREAK || gm.finalPending || isFreshFinalWindow(gm, nowMs)) {
          KeyBuf kb;
          copyStr(kb.k, sizeof(kb.k), gm.key);
          trackedLiveKeys.push_back(kb);
        }
      }
    }
    // Reuse last evening's full 8/12-game cache while its games continue.
    // Weekly football and multi-day golf use their own request dates.
    auto primaryDate = [&](int li) { return overnight && usesDailyTeamBoard(li) ? dYest : dToday; };
    const char* secondaryDate = overnight ? dToday : dYest;
    auto wasLiveOrFresh = [&](const char* key) {
      for (const auto& kb : trackedLiveKeys)
        if (strEq(kb.k, key)) return true;
      return false;
    };
    auto isPinnedKey = [&](const char* key) {
      return pinnedKey[0] && strEq(pinnedKey, key);
    };
    auto reserveRank = [&](const GameInfo& g) {
      return retentionRank(g, pinnedKey, wasLiveOrFresh);
    };
    const RecapSelection recap{history, day, activeKey};
    auto preferForCache = [&](const GameInfo& a, const GameInfo& b) {
      return recap.prefer(a, b, reserveRank, rules);
    };
    auto isTodayLocal = [&](time_t ep) -> bool {
      if (ep <= MIN_VALID_EPOCH) return true;
      struct tm gt;
      localtime_r(&ep, &gt);
      return gt.tm_year == tt.tm_year && gt.tm_yday == tt.tm_yday;
    };

    auto keepGameCandidate = [&](const GameInfo& g) -> bool {
      // Keep NFL finals longer (~56h) so Sunday/Thursday recaps stay visible across the week.
      long finalMaxAge = (g.league == L_NFL) ? (56L * 3600L) : (28L * 3600L);
      if (g.state == GS_FINAL && g.startEpoch < now - finalMaxAge) return false;
      if (g.league == L_PGA) return true;
      return keepCollegeCandidate(g, s.collegeScope, matchesAnyFavorite(s, g),
                                  isPinnedKey(g.key), wasLiveOrFresh(g.key));
    };

    bool favoritesCleared = false;
    bool earlyFocusLive = false;
    auto emitEarlyLive = [&](const GameInfo& game) {
      if (game.league == L_PGA || !isPrimaryGame(game)) return;
      const bool focusLive = game.state == GS_LIVE &&
                             (rules.top(game) || (game.league == L_CFB && rules.marquee(game)));
      if (focusLive) earlyFocusLive = true;
      if (!onLiveFocus) return;
      const bool eligibleLive = focusLive || (favoritesCleared && (game.state == GS_LIVE || game.state == GS_BREAK));
      if (eligibleLive) onLiveFocus(game);
    };

    auto fetchBoard = [&](const String& url, LeagueId lg, std::vector<GameInfo>& dst, bool favsOnly,
                          size_t maxNonFav, size_t hardMaxTotal, bool liveOnlyFilter = false,
                          time_t* nextStartOut = nullptr, bool* moreResults = nullptr) -> bool {
      if (nextStartOut) *nextStartOut = 0;
      size_t resultCount = 0;
      JsonDocument filter;
      if (lg == L_PGA) Golf::buildFilter(filter.to<JsonObject>());
      else buildEventFilter(filter.to<JsonObject>(), lg);
      JsonDocument doc;
      // Never grow a vector in readBoardEvents while mbedTLS owns its buffers.
      // Reserve before the request, and leave the previous cache intact on failure.
      if (heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) <
          hardMaxTotal * sizeof(GameInfo) + 1024) {
        partial = true;
        memoryPressure = true;
        return false;
      }
      dst.reserve(hardMaxTotal);
      auto collect = [&](JsonVariantConst ev) {
        GameInfo g;
        if (lg == L_PGA) {
          if (!Golf::parse(ev, g, now) || !keepGameCandidate(g)) return;
          if (g.state == GS_PRE && g.startEpoch > 0 && nextStartOut &&
              (*nextStartOut == 0 || g.startEpoch < *nextStartOut)) {
            *nextStartOut = g.startEpoch;
          }
          if (liveOnlyFilter && g.state != GS_LIVE && g.state != GS_BREAK &&
              !wasLiveOrFresh(g.key) && !isPinnedKey(g.key)) return;
          const char* channel = ev["competitions"][0]["broadcasts"][0]["names"][0] | "";
          copyStr(g.broadcast, sizeof(g.broadcast), normalizeBroadcast(channel).c_str());
          g.priority = Golf::priority(g, rules.boost[L_PGA]);
          retainGame(dst, g, hardMaxTotal, maxNonFav, rules, preferForCache);
          return;
        }
        if (!parseEvent(ev, lg, g, now)) return;
        g.isFavorite = matchesAnyFavorite(s, g);
        if ((favsOnly && !g.isFavorite) || !keepGameCandidate(g)) return;
        if (g.state == GS_PRE && g.startEpoch > 0 && nextStartOut &&
            (*nextStartOut == 0 || g.startEpoch < *nextStartOut)) {
          *nextStartOut = g.startEpoch;
        }
        if (liveOnlyFilter) {
          if (g.state == GS_PRE && !isPinnedKey(g.key)) return;
          if (g.state == GS_FINAL && !wasLiveOrFresh(g.key) && !isPinnedKey(g.key)) return;
        }
        g.isPreferredConf = matchesPrefConf(g, s.prefConfMask);
        g.priority = computePriority(g);
        if (moreResults && recap.eligible(g)) ++resultCount;
        recap.rank(g);
        const size_t cap = recap.ordinaryLimit(g, maxNonFav, hardMaxTotal);
        retainGame(dst, g, hardMaxTotal, cap, rules, preferForCache);
      };
      if (!httpGetJson(url, doc, filter, collect, lg == L_PGA)) {
        dst.clear();
        return false;
      }
      okCount++;
      if (moreResults) {
        size_t retained = 0;
        for (const auto& g : dst) if (recap.eligible(g)) ++retained;
        *moreResults = resultCount > retained;
      }
      std::sort(dst.begin(), dst.end(), higherPriority);
      // Only a complete, fresh scoreboard can start the display. A team's
      // nextEvent, cached games and partially decoded responses cannot.
      if (lg != L_PGA) {
        for (const auto& game : dst) emitEarlyLive(game);
      }
      if (dst.empty()) std::vector<GameInfo>().swap(dst);
      return true;
    };

    // Deduplicating accumulator (avoids holding all + uniq + kept simultaneously in RAM).
    // Day caches are populated once per league. Keep pointers until all TLS
    // calls finish. Do not clear or resize a contributing cache before copying.
    // Before backfill selection only a playing primary game is guaranteed
    // to make the board. An already selected busy slate uses liveLeaguesOnly.
    bool anyPrimaryLive = false, primaryPlaying = false;
    std::vector<KeyBuf> liveKeys;
    liveKeys.reserve(MIN_LIVE_FILL_GAMES);
    auto noteLive = [&](const GameInfo& g) {
      if (!inLiveSlate(g)) return;
      if (isPrimaryGame(g) || matchesAnyFavorite(s, g)) {
        anyPrimaryLive = true;
        if (g.state == GS_LIVE && !confirmedStoppage(g)) primaryPlaying = true;
      }
      if (liveKeys.size() >= MIN_LIVE_FILL_GAMES) return;
      for (const auto& kb : liveKeys)
        if (strEq(kb.k, g.key)) return;
      KeyBuf kb;
      copyStr(kb.k, sizeof(kb.k), g.key);
      liveKeys.push_back(kb);
    };
    auto fullLiveNow = [&]() -> bool {
      return liveLeaguesOnly || (primaryPlaying && liveKeys.size() >= MIN_LIVE_FILL_GAMES);
    };
    auto liveDayNow = [&]() -> bool {
      return fullLiveNow() || anyPrimaryLive;
    };
    std::vector<const GameInfo*> candidates;
    candidates.reserve(HARD_MAX_KEPT_GAMES);
    auto pushUniq = [&](GameInfo& g) {
      if (!keepGameCandidate(g)) return;
      noteLive(g);
      if (fullLiveNow() && g.state != GS_LIVE && g.state != GS_BREAK &&
          !wasLiveOrFresh(g.key) && !isPinnedKey(g.key)) return;
      for (const auto* u : candidates)
        if (strEq(u->key, g.key)) return;
      // Cached leagues can be older than several display turns.
      if (history) recap.rank(g);
      if ((int)candidates.size() >= HARD_MAX_KEPT_GAMES) {
        if (history) {
          recap.replaceWeakest(candidates, g, preferForCache);
          return;
        }
        // Honor the same reservations when a later league fills the combined pool.
        const bool must = matchesAnyFavorite(s, g) || reserveRank(g) > 0;
        if (!must) return;
        int victim = -1;
        for (int i = 0; i < (int)candidates.size(); i++) {
          const auto& u = *candidates[i];
          if (reserveRank(u) > 0 || rules.featured(u) || matchesAnyFavorite(s, u)) continue;
          if (victim < 0 || u.startEpoch > candidates[victim]->startEpoch) victim = i;
        }
        // Even a full slate of live or marquee events must leave room
        // for a playing favorite discovered by a later conference request.
        if (victim < 0 && reserveRank(g) > 0) {
          auto weakest = std::make_pair(reserveRank(g), rules.rank(g));
          for (int i = 0; i < (int)candidates.size(); ++i) {
            const auto& u = *candidates[i];
            const auto rank = std::make_pair(reserveRank(u), rules.rank(u));
            if (rank < weakest) { weakest = rank; victim = i; }
          }
        }
        if (victim < 0) return;
        candidates[victim] = &g;
        return;
      }
      candidates.push_back(&g);
    };

    const bool heapRoomy = largestDataBlock() >= MIN_EXTRA_BOARD_HEAP;
    uint8_t order[L_COUNT];
    memcpy(order, s.leagueOrder, L_COUNT);
    normalizeLeagueOrder(order);
    uint8_t leagueRank[L_COUNT];
    for (int oi = 0; oi < L_COUNT; oi++) leagueRank[order[oi]] = (uint8_t)oi;
    // The first pass checks favorite leagues/conferences first in user league order.
    // If no favorite is playing, it immediately finishes all enabled leagues' today
    // scoreboards over the same keep-alive TLS socket so boot stays fast.
    const int priorityCount = fastBoot ? prioritizeFavoriteLeagues(order, s) : 0;

    auto fetchLeagueToday = [&](int li, bool liveOrFast, bool liveOnlyFilter, bool fastBootSubset = false) -> bool {
      DayCache& tc = todayCache[li];
      String base = String("https://site.api.espn.com/apis/site/v2/sports/") + leagueInfo(li).path + "/scoreboard";
      String url;
      size_t cap = (li == L_NFL) ? 16 : 8;
      size_t hardCap = (li == L_NFL) ? 20 : (liveOnlyFilter ? 16 : 12);
      if (li == L_PGA) {
        url = base + "?dates=" + dToday + "-" + dTom;
        cap = hardCap = 3;
      } else if (li == L_NFL) {
        url = base + "?limit=80";
      } else if (li == L_CFB) {
        url = s.collegeScope == 1 ? (base + "?groups=80&limit=100") : (base + "?limit=50");
        if (liveOrFast) {
          url += "&dates=";
          if (tt.tm_hour < 5) { url += dYest; url += "-"; }
          url += dToday;
        }
      } else if (li == L_CBB || li == L_WCBB) {
        // During Pass 1 fastBoot, fetch the lightweight Top 25 / featured board (~23-220 KB)
        // instead of the multi-megabyte full D1 dump (groups=50&limit=300), then upgrade in Pass 2.
        const bool fullD1 = (s.collegeScope == 1) && !fastBootSubset;
        url = (fullD1 ? (base + "?groups=50&limit=300&dates=") : (base + "?limit=50&dates=")) + primaryDate(li);
      } else {
        url = base + "?limit=80&dates=" + primaryDate(li);
      }
      std::vector<GameInfo> fresh;
      time_t nextStart = 0;
      if (!fetchBoard(url, (LeagueId)li, fresh, false, cap, hardCap, liveOnlyFilter, &nextStart,
                      &tc.moreResults)) return false;
      hadFreshData = true;
      tc.games = std::move(fresh);
      tc.date = primaryDate(li);
      // If CFB was date-filtered on an idle boot, let discovery still load the full weekly/bowl schedule.
      tc.at = (li == L_CFB && liveOrFast && !liveLeaguesOnly) ? 0 : millis();
      tc.liveOnly = liveOnlyFilter;
      tc.fastSubset = (s.collegeScope == 1) && fastBootSubset && (li == L_CBB || li == L_WCBB);
      tc.nextStartEpoch = nextStart;
      tc.hadLive = false;
      for (const auto& g : tc.games) {
        if (g.state == GS_LIVE || g.state == GS_BREAK) {
          tc.hadLive = true;
          noteLive(g);
        }
      }
      return true;
    };

    bool fetchedToday[L_COUNT] = {};
    // A date filter keeps the initial CFP request small even when the
    // national feed spans the entire bowl season. Include late games.
    bool haveNationalCfb = false;
    if (earlyCfbBoard(s, fastBoot, tt.tm_mon)) {
      if (fetchLeagueToday(L_CFB, true, false)) {
        haveNationalCfb = fetchedToday[L_CFB] = true;
        for (auto& g : todayCache[L_CFB].games) {
          if (!priorityCount || (g.state == GS_LIVE && rules.marquee(g))) pushUniq(g);
        }
      }
    }
    if (fastBoot) {
      // Keep long-lived cache allocations out of the TLS record buffers'
      // address range. Growing these between requests fragments the heap.
      if (!s.favorites.empty()) {
        favCache.reserve(s.favorites.size());
        confCache.reserve(s.favorites.size());
        favPool.reserve(FAV_POOL_MAX);
      }
      for (const auto& f : s.favorites) {
        if (!s.leagueOn[f.league] || !leagueInfo(f.league).college || !isDigitsOnly(f.teamId)) continue;
        if (scoresPaused() || memoryPressure) break;
        auto& fc = favoriteCache(f);
        if (!fc.groupId[0]) fetchTeamInfo(f, fc, now, true);
      }
    }

    auto checkFavoriteGroups = [&](LeagueId league) {
      bool covered = true;
      for (const auto& f : s.favorites) {
        if (f.league != league) continue;
        const auto& fc = favoriteCache(f);
        if (!isDigitsOnly(fc.groupId)) { covered = false; continue; }
        // If today's FBS CFB board already ran, Power 4 teams are already covered.
        if (league == L_CFB && haveNationalCfb && s.collegeScope == 1 && confBitFor(L_CFB, atoi(fc.groupId))) continue;
        char key[sizeof(ConfCache::key)];
        snprintf(key, sizeof(key), "%d:%s", (int)league, fc.groupId);
        auto cc = std::find_if(confCache.begin(), confCache.end(), [&](const ConfCache& c) {
          return strEq(c.key, key);
        });
        if (cc != confCache.end() && cc->todayAt && strEq(cc->todayDate, dToday)) continue;
        std::vector<GameInfo> fresh;
        String url = String("https://site.api.espn.com/apis/site/v2/sports/") + leagueInfo(league).path +
                     "/scoreboard?limit=50&groups=" + fc.groupId;
        if (league != L_CFB) url = url + "&dates=" + dToday;
        // Keep the usual coverage from this same response. Only favorites
        // are published early, the other events wait for normal rotation.
        const bool full = s.collegeScope == 1 && confBitFor(league, atoi(fc.groupId));
        const size_t ordinary = full ? (league == L_CFB ? 8 : 6) : 4;
        if (!fetchBoard(url, league, fresh, !full, ordinary, MAX_FAVORITE_GAMES)) {
          covered = false;
          continue;
        }
        hadFreshData = true;
        if (cc == confCache.end()) {
          confCache.emplace_back();
          cc = confCache.end() - 1;
          copyStr(cc->key, sizeof(cc->key), key);
        }
        updateConference(*cc, fresh, dToday, now);
        for (const auto& g : fresh) noteLive(g);
      }
      return covered;
    };

    if (fastBoot) {
      // Stage 1a: check favorite leagues & conferences first so live favorites always lead.
      for (int oi = 0; oi < priorityCount; oi++) {
        int li = (int)order[oi];
        if (!s.leagueOn[li]) {
          todayCache[li] = DayCache();
          yestCache[li] = DayCache();
          tomCache[li] = DayCache();
          continue;
        }
        if (leagueInfo(li).college && checkFavoriteGroups((LeagueId)li)) continue;
        if (li == L_CFB && haveNationalCfb) continue;
        if (fetchLeagueToday(li, true, fullLiveNow(), true)) fetchedToday[li] = true;
        for (auto& g : todayCache[li].games) pushUniq(g);
      }

      // Stage 1b: if no favorite/CFP marquee is live, immediately scan remaining enabled
      // leagues' lightweight today scoreboards over the same keep-alive TLS socket so boot
      // finishes in seconds (full D1 CBB/WCBB, yesterday & tomorrow load in background Pass 2).
      if (!earlyFocusLive) {
        if (!partial) {
          favoritesCleared = true;
          if (onFavoritesChecked) onFavoritesChecked();
          // Emit any live games already fetched inside favorite leagues/conferences.
          for (int i = 0; i < L_COUNT; ++i) {
            if (!fetchedToday[i] || i == L_PGA) continue;
            for (const auto& g : todayCache[i].games) emitEarlyLive(g);
          }
          for (const auto& g : confPool) emitEarlyLive(g);
        }
        if (haveNationalCfb) {
          for (auto& g : todayCache[L_CFB].games) pushUniq(g);
        }
        for (int pass = 0; pass < 2; ++pass) {
          for (int oi = 0; oi < L_COUNT; ++oi) {
            int li = (int)order[oi];
            if (!s.leagueOn[li]) continue;
            const bool isBigCollege = (li == L_CBB || li == L_WCBB);
            if ((pass == 0) == isBigCollege) continue;
            if (fetchedToday[li]) continue;
            if (scoresPaused() || memoryPressure || consecHttpFails >= 3) break;
            if (fetchLeagueToday(li, true, fullLiveNow(), true)) fetchedToday[li] = true;
            for (auto& g : todayCache[li].games) pushUniq(g);
          }
        }
        const bool needD1Upgrade = s.collegeScope == 1 && (s.leagueOn[L_CBB] || s.leagueOn[L_WCBB]);
        // If a full live slate already fills the board and no pre-5am yesterday or D1 upgrade is needed, finish in Pass 1.
        bootComplete = !partial && fullLiveNow() && tt.tm_hour >= 5 && !needD1Upgrade;
        // Once favorites and today's fast boards are checked, the display can dismiss the splash
        // immediately while Pass 2 enriches full D1, yesterday, tomorrow & upcoming schedules.
        todayFastChecked = favoritesCleared && (!partial || !candidates.empty() || !confPool.empty());
        if (bootComplete && todayCache[L_CFB].date == dToday && todayCache[L_CFB].at == 0) {
          todayCache[L_CFB].at = millis();
        }
      }
    } else {
      bool todayHasFinal = false;
      for (int oi = 0; oi < L_COUNT; oi++) {
        int li = (int)order[oi];
        if (!s.leagueOn[li]) {
          todayCache[li] = DayCache();
          yestCache[li] = DayCache();
          tomCache[li] = DayCache();
          continue;
        }
        DayCache& tc = todayCache[li];
        bool leagueHasLiveOrSoon = tc.hadLive || startDueForLivePoll(tc.nextStartEpoch, now);
        if (!leagueHasLiveOrSoon) {
          for (const auto& g : tc.games) {
            if (g.state == GS_PRE && startDueForLivePoll(g.startEpoch, now)) {
              leagueHasLiveOrSoon = true;
              break;
            }
          }
        }
        // Reuse fresh todayCache briefly for live leagues (< 15s), or up to 90s for idle leagues.
        // Always refresh if upgrading a fast-boot Top-25 subset to full D1 or transitioning from live-only cache.
        const bool refill = tc.moreResults && recap.needsRefill(tc.games);
        uint32_t freshWindow = (leagueHasLiveOrSoon || refill) ? 15000UL : 90000UL;
        if (li == L_PGA && leagueHasLiveOrSoon) freshWindow = 45000UL;
        bool freshCache = tc.at != 0 && tc.date == primaryDate(li) && !tc.fastSubset && (!tc.liveOnly || fullLiveNow()) &&
                          (nowMs - tc.at < freshWindow);
        bool needToday = !tc.at || tc.date != primaryDate(li) || tc.fastSubset || (tc.liveOnly && !fullLiveNow()) ||
                         (!freshCache && (!liveLeaguesOnly || leagueHasLiveOrSoon || (nowMs - tc.at > 180000UL)));

        if (needToday) {
          fetchLeagueToday(li, liveDayNow(), fullLiveNow());
        }
        for (auto& g : tc.games) {
          if (g.state == GS_FINAL && isPrimaryGame(g) && isTodayLocal(g.startEpoch)) todayHasFinal = true;
          pushUniq(g);
        }

        if (usesDailyTeamBoard(li)) {
          String base = String("https://site.api.espn.com/apis/site/v2/sports/") + leagueInfo(li).path + "/scoreboard";
          const char* lim = leagueInfo(li).college ? "50" : "80";
          DayCache& yc = yestCache[li];
          const bool liveNow = liveDayNow();
          if (liveNow && !yc.hadLive && tt.tm_hour >= 5) {
            if (!yc.games.empty()) {
              yc.games.clear();
              yc.games.shrink_to_fit();
              yc.at = 0;
            }
          } else {
            const bool liveOnlyYest = tt.tm_hour >= 5 ? liveNow : fullLiveNow();
            bool needYest = yc.at == 0 || yc.date != secondaryDate || yc.hadLive ||
                            (overnight && startDueForLivePoll(yc.nextStartEpoch, now)) ||
                            (yc.liveOnly && !liveOnlyYest) || (nowMs - yc.at > 600000UL);
            // Skip yesterday finals once today's finals have started (after 5 AM) unless yesterday still had live play.
            bool skipYestIdle = !yc.hadLive && tt.tm_hour >= 5 && todayHasFinal;
            if (needYest && heapRoomy && !skipYestIdle && !(liveNow && !yc.hadLive && tt.tm_hour >= 5)) {
              std::vector<GameInfo> fresh;
              time_t nextStart = 0;
              if (fetchBoard(base + "?limit=" + lim + "&dates=" + secondaryDate, (LeagueId)li, fresh, false,
                             4, 6, liveOnlyYest, &nextStart)) {
                yc.games = std::move(fresh);
                yc.date = secondaryDate;
                yc.nextStartEpoch = nextStart;
                yc.at = millis();
                yc.liveOnly = liveOnlyYest;
                yc.hadLive = false;
                for (const auto& g : yc.games) {
                  if (g.state == GS_LIVE || g.state == GS_BREAK) {
                    yc.hadLive = true;
                    noteLive(g);
                  }
                }
              }
            }
            for (auto& g : yc.games) pushUniq(g);
          }

          // Only fetch tomorrow's schedule when idle and today's slate isn't already busy (<16 cards).
          DayCache& tmc = tomCache[li];
          if (liveDayNow() || !heapRoomy || (int)candidates.size() >= 16) {
            if (!tmc.games.empty()) {
              tmc.games.clear();
              tmc.games.shrink_to_fit();
              tmc.at = 0;
            }
          } else {
            bool needTom = tmc.at == 0 || tmc.date != dTom || (nowMs - tmc.at > 900000UL);
            if (needTom) {
              std::vector<GameInfo> fresh;
              if (fetchBoard(base + "?limit=50&dates=" + dTom, (LeagueId)li, fresh, false, 3, 5)) {
                tmc.games = std::move(fresh);
                tmc.date = dTom;
                tmc.at = millis();
              }
            }
            for (auto& g : tmc.games) pushUniq(g);
          }
        }
      }

      favCache.erase(std::remove_if(favCache.begin(), favCache.end(), [&](const FavCache& c) {
        for (const auto& f : s.favorites) {
          char k[16];
          snprintf(k, sizeof(k), "%d:%s", (int)f.league, f.teamId.c_str());
          if (strEq(c.key, k)) return false;
        }
        return true;
      }), favCache.end());

      // Drop pooled games for removed favorites / disabled leagues so pools never carry dead weight.
      favPool.erase(std::remove_if(favPool.begin(), favPool.end(), [&](const GameInfo& g) {
        return !s.leagueOn[g.league] || !matchesAnyFavorite(s, g);
      }), favPool.end());
      confPool.erase(std::remove_if(confPool.begin(), confPool.end(), [&](const GameInfo& g) {
        return !s.leagueOn[g.league] || (s.collegeScope == 0 && !matchesAnyFavorite(s, g));
      }), confPool.end());

      struct ConfTarget {
        LeagueId league;
        String groupId;
        String key;
        bool favsOnly;
        bool hasFav;
      };
      std::vector<ConfTarget> confTargets;
      auto addConfTarget = [&](LeagueId lg, const char* gid, bool favsOnly) {
        String ckey = String((int)lg) + ":" + gid;
        for (auto& t : confTargets) {
          if (t.key == ckey) {
            if (!favsOnly) t.favsOnly = false;
            if (favsOnly) t.hasFav = true;
            return;
          }
        }
        confTargets.push_back({lg, String(gid), ckey, favsOnly, favsOnly});
      };

      const bool liveSlate = liveDayNow();
      // Favorites fallback: guarantee college conference groupIds and (when idle) upcoming games.
      // During live play, skip fetching next-week schedules for idle favorites.
      for (const auto& f : s.favorites) {
        if (!s.leagueOn[f.league] || !isDigitsOnly(f.teamId)) continue;
        bool onBoard = false;
        for (const auto* g : candidates)
          if (teamMatches(f, *g) && g->state != GS_FINAL) onBoard = true;
        FavCache* fc = &favoriteCache(f);
        bool needGroup = leagueInfo(f.league).college && !fc->groupId[0];
        bool need = (needGroup || (!liveSlate && !onBoard)) &&
                    (fc->at == 0 || millis() - fc->at > 600000UL ||
                     (fc->nextStartEpoch > 0 && fc->nextStartEpoch <= now + 3 * 3600));
        if (need && fetchTeamInfo(f, *fc, now)) okCount++;
        if (leagueInfo(f.league).college && isDigitsOnly(fc->groupId)) {
          // When collegeScope == 1, today's D1/FBS board (groups=50/80) already includes
          // all Power 4/5 and D1 games. Only query favorite conferences separately for
          // collegeScope == 0, non-FBS CFB favorites (e.g. FCS), or idle yesterday finals.
          const bool needConfToday = (s.collegeScope == 0) ||
              (f.league == L_CFB && !confBitFor(L_CFB, atoi(fc->groupId)));
          const bool needConfYest = !liveSlate && !todayHasFinal && f.league != L_CFB;
          if (needConfToday || needConfYest) addConfTarget(f.league, fc->groupId, true);
        }
      }
      if (!liveSlate) {
        for (auto& g : favPool) pushUniq(g);
      }

      confCache.erase(std::remove_if(confCache.begin(), confCache.end(), [&](const ConfCache& c) {
        for (const auto& t : confTargets)
          if (strEq(c.key, t.key.c_str())) return false;
        return true;
      }), confCache.end());
      if (confTargets.empty()) {
        confPool.clear();
        confPool.shrink_to_fit();
      }

      for (const auto& t : confTargets) {
        ConfCache* cc = nullptr;
        for (auto& c : confCache)
          if (strEq(c.key, t.key.c_str())) cc = &c;
        if (!cc) {
          confCache.push_back(ConfCache());
          cc = &confCache.back();
          copyStr(cc->key, sizeof(cc->key), t.key.c_str());
        }
        bool soon = cc->nextStartEpoch > 0 && cc->nextStartEpoch <= now + 7200;
        uint32_t age = millis() - cc->todayAt;
        const bool needConfToday = (s.collegeScope == 0) ||
            (t.league == L_CFB && !confBitFor(L_CFB, atoi(t.groupId.c_str())));
        bool need = needConfToday &&
                    (cc->todayAt == 0 || ((cc->todayHadLive || soon) && age >= 15000UL) ||
                     age > 600000UL || strcmp(cc->todayDate, dToday) != 0);
        String base = String("https://site.api.espn.com/apis/site/v2/sports/") + leagueInfo(t.league).path +
                      "/scoreboard?limit=50&groups=" + t.groupId;
        size_t maxNF = t.favsOnly ? 4 : (t.league == L_CFB ? 8 : 6);
        size_t hardMax = t.favsOnly ? 6 : 10;
        if (need) {
          std::vector<GameInfo> fresh;
          String url = (t.league == L_CFB) ? base : (base + "&dates=" + dToday);
          if (fetchBoard(url, t.league, fresh, t.favsOnly, maxNF, hardMax, fullLiveNow())) {
            updateConference(*cc, fresh, dToday, now);
            for (const auto& g : fresh) noteLive(g);
          }
        }
        // Yesterday's conference finals only for favorites' conferences when idle before today's games finish.
        if (t.hasFav && t.league != L_CFB && !liveSlate && (!todayHasFinal || cc->yestHadLive || tt.tm_hour < 5)) {
          bool needYest = cc->yestAt == 0 || strcmp(cc->yestDate, dYest) != 0 || cc->yestHadLive ||
                          (millis() - cc->yestAt > 600000UL);
          if (needYest) {
            std::vector<GameInfo> fresh;
            if (fetchBoard(base + "&dates=" + dYest, t.league, fresh, true, maxNF, hardMax)) {
              cc->yestAt = millis();
              copyStr(cc->yestDate, sizeof(cc->yestDate), dYest);
              cc->yestHadLive = false;
              for (auto& g : fresh) {
                g.isFavorite = true;
                g.isPreferredConf = matchesPrefConf(g, s.prefConfMask);
                g.priority = computePriority(g);
                if (g.state == GS_LIVE || g.state == GS_BREAK) cc->yestHadLive = true;
              }
              mergePool(confPool, fresh, CONF_POOL_MAX, now);
            }
          }
        }
      }
    }  // !fastBoot
    for (auto& g : confPool) pushUniq(g);

    if (scoresPaused()) {
      lastError = "paused";
      return false;
    }
    if (memoryPressure) {
      lastError = "TLS retry";
      if (fastBoot || !hadFreshData) return false;
      // Keep this sweep's observations even if a later request failed. Run
      // the normal clock and regression guards, then return only a patch.
      candidates.erase(std::remove_if(candidates.begin(), candidates.end(), [&](const GameInfo* g) {
        return g->state == GS_PRE || (int32_t)(g->observedMs - nowMs) < 0;
      }), candidates.end());
    }
    if (consecHttpFails >= 3 && !okCount) {
      lastError = "net fail";
      return false;
    }
    if (!okCount && (partial || fastBoot)) {
      lastError = "no data (offline?)";
      return false;
    }
    // Sort and compact the output itself, without another board-sized allocation.
    auto& kept = out;
    if (largestDataBlock() < candidates.size() * sizeof(GameInfo) + 1024) {
      memoryPressure = true;
      lastError = "board retry";
      return false;
    }
    kept.reserve(candidates.size());
    for (const auto* candidate : candidates) {
      kept.push_back(*candidate);
      auto& game = kept.back();
      if (game.state == GS_PRE && game.league != L_PGA)
        copyStr(game.statusText, sizeof(game.statusText), formatStart(game.startEpoch, now).c_str());
    }
    uint32_t trackNow = millis();
    for (auto& g : kept) {
      g.isFavorite = matchesAnyFavorite(s, g);
      g.isPreferredConf = g.league != L_PGA && matchesPrefConf(g, s.prefConfMask);
      // Use the already-published board for history. A second 52-game vector
      // consumed the large contiguous blocks required during TLS handshakes.
      GameInfo old;
      const GameInfo* oldPtr = nullptr;
      bool wasFinalPending = false;
      {
        LockGuard lock;
        for (size_t i = 0; i < app().games.size(); ++i) {
          const auto& o = app().games[i];
          if (strEq(o.key, g.key)) {
            wasFinalPending = o.finalPending;
            old = app().broadcasts.latest(o, i);
            oldPtr = &old;
            break;
          }
        }
      }
      if (g.league == L_PGA) {
        // A birdie lowers the score and the identity of each row can change.
        // Only reject older rounds, not improved scores or a restart after rain.
        if (oldPtr && holdRegression(*oldPtr, g)) g = *oldPtr;
        else applyLiveTracking(g, oldPtr, trackNow);
        if (wasFinalPending && g.state == GS_FINAL && g.wentFinalMs == 0) g.wentFinalMs = trackNow ? trackNow : 1;
        g.priority = Golf::priority(g, rules.boost[L_PGA]);
        continue;
      }
      if (oldPtr) normalizeQuarterBreak(*oldPtr, g);
      computeDramaFlags(g);
      if (oldPtr) {
        bool recentlyFast = oldPtr->lastFastPollMs != 0 && (trackNow - oldPtr->lastFastPollMs < 15000UL);
        bool hold = holdRegression(*oldPtr, g);
        bool keepFresherPrev = hold ||
                               (oldPtr->lastFastPollMs && (int32_t)(g.observedMs - oldPtr->observedMs) < 0) ||
                               (recentlyFast && (oldPtr->state == GS_LIVE || oldPtr->state == GS_BREAK) &&
                                g.state == oldPtr->state && g.period == oldPtr->period &&
                                g.awayScore == oldPtr->awayScore && g.homeScore == oldPtr->homeScore &&
                                (oldPtr->clockSec < 0 || g.clockSec < 0 || g.clockSec >= oldPtr->clockSec));
        if (keepFresherPrev) {
          bool fav = g.isFavorite;
          bool pref = g.isPreferredConf;
          uint32_t observed = g.observedMs;
          g = *oldPtr;
          if (hold && (int32_t)(observed - g.observedMs) > 0) {
            g.regressStrikes = 1;
            g.observedMs = observed;
          }
          g.isFavorite = fav;
          g.isPreferredConf = pref;
          if (wasFinalPending && g.state == GS_FINAL && g.wentFinalMs == 0) g.wentFinalMs = trackNow ? trackNow : 1;
          computeDramaFlags(g);
          g.priority = computePriority(g);
          continue;
        }
      }
      g.regressStrikes = 0;
      applyLiveTracking(g, oldPtr, trackNow);
      if (wasFinalPending && g.state == GS_FINAL && g.wentFinalMs == 0) g.wentFinalMs = trackNow ? trackNow : 1;
      g.priority = computePriority(g);
    }

    if (memoryPressure) return false;  // out is safe for refreshLive only.
    lastError = "";
    // Rebind the current card at publication. A slow sweep may span
    // several turns, and feed tracking can replace a cached observation.
    if (history) {
      LockGuard lock;
      copyStr(activeKey, sizeof(activeKey), app().activeGameKey);
      recap.prepareForPublish(kept, app().games, s.leagueOn, reserveRank);
    }

    auto idleTier = [&](const GameInfo& g) -> int {
      bool todayOrFinal = (g.state == GS_FINAL) || isTodayLocal(g.startEpoch);
      if (g.isFavorite) return todayOrFinal ? 0 : 2;
      return todayOrFinal ? 1 : 3;
    };

    std::sort(kept.begin(), kept.end(), [&](const GameInfo& a, const GameInfo& b) {
      const int cmp = recap.compare(a, b, reserveRank);
      if (cmp) return cmp > 0;
      if (inLiveSlate(a)) {
        if (rules.rank(a) != rules.rank(b)) return rules.rank(a) > rules.rank(b);
        if (a.priority != b.priority) return a.priority > b.priority;
        if (leagueRank[a.league] != leagueRank[b.league]) return leagueRank[a.league] < leagueRank[b.league];
        return a.startEpoch < b.startEpoch;
      }
      // 4-tier non-live order:
      // 0: Fav finals/today -> 1: Other leagues finals/today (League Order) ->
      // 2: Fav later this week (soonest) -> 3: Other leagues later this week (soonest, League Order tiebreaker).
      int ta = idleTier(a), tb = idleTier(b);
      if (ta != tb) return ta < tb;
      if (ta == 0) {
        bool aFin = (a.state == GS_FINAL), bFin = (b.state == GS_FINAL);
        if (aFin != bFin) return aFin;
        if (a.startEpoch != b.startEpoch) return a.startEpoch < b.startEpoch;
        return a.priority > b.priority;
      }
      if (ta == 1) {
        if (leagueRank[a.league] != leagueRank[b.league]) return leagueRank[a.league] < leagueRank[b.league];
        bool aFin = (a.state == GS_FINAL), bFin = (b.state == GS_FINAL);
        if (aFin != bFin) return aFin;
        if (a.priority != b.priority) return a.priority > b.priority;
        return a.startEpoch < b.startEpoch;
      }
      if (ta == 2) {
        if (a.startEpoch != b.startEpoch) return a.startEpoch < b.startEpoch;
        return a.priority > b.priority;
      }
      if (a.startEpoch != b.startEpoch) return a.startEpoch < b.startEpoch;
      if (leagueRank[a.league] != leagueRank[b.league]) return leagueRank[a.league] < leagueRank[b.league];
      return a.priority > b.priority;
    });

    // Use the same cutoff as the rotation, including games continuing after midnight.
    if (applyLiveSlateFilter(kept, trackNow, pinnedKey, [&](time_t start) { return day.contains(start); })) {
      for (int i = 0; i < L_COUNT; i++) {
        if (!tomCache[i].games.empty()) {
          tomCache[i].games.clear();
          tomCache[i].games.shrink_to_fit();
          tomCache[i].at = 0;
        }
        if (tt.tm_hour >= 5 && !yestCache[i].hadLive && !yestCache[i].games.empty()) {
          yestCache[i].games.clear();
          yestCache[i].games.shrink_to_fit();
          yestCache[i].at = 0;
        }
      }
    }

    bool moreResults = recap.limitBoard(kept, s.maxGames);
    for (const auto& cache : todayCache) moreResults |= cache.moreResults;
    refillSoon = fastRecapRefill(out, s.rotationSec, pinnedKey, moreResults);
    if ((!fastBoot || bootComplete) && fastFocusPollMs(out, pinnedKey) == 0) resetConnection();
    if (hadFreshData) lastFetchMs = millis();
    logf("fetched %d kept | heap=%u maxBlk=%u stk=%u", (int)out.size(),
         (unsigned)ESP.getFreeHeap(), (unsigned)largestDataBlock(), (unsigned)uxTaskGetStackHighWaterMark(nullptr));
    return true;
  }

  // A lone ordinary intermission gets a lighter restart check. Pins and
  // featured games keep their normal 3s solo / 4s shared service.
  uint32_t fastFocusPollMs(const std::vector<GameInfo>& games, const char* pinnedKey = nullptr) {
    auto idxs = getFocusLiveIndices(games, pinnedKey);
    if (idxs.empty()) return 0;
    const auto& first = games[idxs.front()];
    if (!rules.featured(first) && !strEq(first.key, pinnedKey)) return 6000UL;
    return idxs.size() == 1 ? 3000UL : 4000UL;
  }

  // Full / league-filtered background sweep interval.
  uint32_t nextFullPollMs(const std::vector<GameInfo>& games, const char* pinnedKey = nullptr) {
    // A focus game can outlast a busy slate. Refill the missing day's
    // results before applying the longer focus-game sweep interval.
    if (!isFullLiveSlate(games)) {
      for (const auto& cache : todayCache)
        if (cache.liveOnly) return 10000UL;
    }
    if (refillSoon && strEmpty(pinnedKey)) return 15000UL;
    auto focus = getFocusLiveIndices(games, pinnedKey);
    if (!focus.empty()) {
      bool allOnBreak = true;
      for (int idx : focus) {
        if (games[idx].state == GS_LIVE) { allOnBreak = false; break; }
      }
      return liveSweepWait(games, millis(), allOnBreak ? 25000UL : 60000UL);
    }
    bool anyLive = false;
    bool startingSoon = false;
    time_t now = time(nullptr);
    for (const auto& g : games) {
      if (g.state == GS_LIVE || g.state == GS_BREAK) anyLive = true;
      else if (g.state == GS_PRE && now > MIN_VALID_EPOCH && g.startEpoch > 0 && g.startEpoch <= now + 600)
        startingSoon = true;
    }
    for (int i = 0; i < L_COUNT; i++) {
      if (todayCache[i].nextStartEpoch > 0 && now > MIN_VALID_EPOCH && todayCache[i].nextStartEpoch <= now + 600)
        startingSoon = true;
    }
    if (anyLive) return liveSweepWait(games, millis(), 20000UL);
    if (startingSoon) return 25000UL;   // Game tips off within 10 min: catch kickoff fast
    return 180000UL;                    // Idle: 3 minutes
  }
};
