#pragma once
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <algorithm>
#include <time.h>
#include "Config.h"
#include "FrameBuffer.h"
#include "RootCerts.h"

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
  char tm[12];
  if (t.tm_min == 0) snprintf(tm, sizeof(tm), "%d%c", h12, t.tm_hour >= 12 ? 'P' : 'A');
  else snprintf(tm, sizeof(tm), "%d:%02d%c", h12, t.tm_min, t.tm_hour >= 12 ? 'P' : 'A');
  char out[24];
  bool sameDay = t.tm_yday == n.tm_yday && t.tm_year == n.tm_year;
  double diff = difftime(epoch, now);
  if (sameDay) snprintf(out, sizeof(out), "%s", tm);
  else if (diff < 6 * 86400.0) snprintf(out, sizeof(out), "%s %s", DOW[t.tm_wday], tm);
  else snprintf(out, sizeof(out), "%s %d", MON[t.tm_mon], t.tm_mday);
  return String(out);
}

inline String periodLabel(LeagueId lg, int period) {
  if (lg == L_CBB) {
    if (period == 1) return "1H";
    if (period == 2) return "2H";
    return period == 3 ? "OT" : String(period - 2) + "OT";
  }
  if (lg == L_NHL) return period <= 3 ? "P" + String(period) : (period == 4 ? "OT" : "SO");
  if (period <= 4) return "Q" + String(period);
  return period == 5 ? "OT" : String(period - 4) + "OT";
}

inline int regulationPeriods(LeagueId lg) {
  if (lg == L_CBB) return 2;
  if (lg == L_NHL) return 3;
  if (lg == L_MLB) return 99;
  return 4;
}

inline int scoreOf(JsonVariantConst s) {
  if (s.is<JsonObjectConst>()) return atoi(s["displayValue"] | "0");
  if (s.is<int>()) return s.as<int>();
  const char* c = s.as<const char*>();
  return c ? atoi(c) : 0;
}

inline bool isNationalBroadcast(const String& b) {
  static const char* L[] = {"ABC", "CBS", "NBC", "FOX", "ESPN", "ESPN2", "FS1", "TNT", "BTN"};
  for (auto n : L)
    if (b.equalsIgnoreCase(n)) return true;
  return false;
}

inline bool isDigitsOnly(const String& s) {
  if (!s.length() || s.length() > 12) return false;
  for (size_t i = 0; i < s.length(); i++) {
    if (s[i] < '0' || s[i] > '9') return false;
  }
  return true;
}

}  // namespace SportsUtil

class SportsFetcher {
 public:
  struct FavCache {
    String key;
    uint32_t at = 0;
    std::vector<GameInfo> games;
  };
  std::vector<GameInfo> prev;
  std::vector<FavCache> favCache;
  String lastError;
  uint32_t lastFetchMs = 0;

  static bool httpGetJson(const String& url, JsonDocument& doc, JsonDocument& filter) {
    WiFiClientSecure client;
    client.setCACert(ROOT_CA_CERTS);
    HTTPClient http;
    http.useHTTP10(true);  // no chunked encoding, so we can stream-parse
    http.setTimeout(10000);
    http.setConnectTimeout(8000);
    if (!http.begin(client, url)) return false;
    http.addHeader("User-Agent", "Mozilla/5.0 ESP32Scoreboard");
    http.addHeader("Accept-Encoding", "identity");
    int code = http.GET();
    if (code != 200) {
      logf("HTTP %d for %s", code, url.c_str());
      http.end();
      client.stop();
      return false;
    }
    DeserializationError e = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter),
                                                  DeserializationOption::NestingLimit(24));
    http.end();
    client.stop();
    if (e) {
      logf("JSON err %s for %s", e.c_str(), url.c_str());
      return false;
    }
    return true;
  }

  static void buildEventFilter(JsonObject ev) {
    ev["id"] = true;
    ev["date"] = true;
    JsonObject c = ev["competitions"][0].to<JsonObject>();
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
    co["team"]["color"] = true;
    co["team"]["alternateColor"] = true;
    c["broadcasts"][0]["names"] = true;
    c["broadcasts"][0]["media"]["shortName"] = true;
    c["situation"]["possession"] = true;
  }

  static bool parseEvent(JsonVariantConst ev, LeagueId lg, GameInfo& g, time_t now) {
    using namespace SportsUtil;
    JsonVariantConst comp = ev["competitions"][0];
    if (comp.isNull()) return false;
    g = GameInfo();
    g.league = lg;
    g.key = String((int)lg) + ":" + String(ev["id"] | "");
    g.startEpoch = parseIso(ev["date"] | "");
    const char* tname = comp["status"]["type"]["name"] | "";
    const char* tstate = comp["status"]["type"]["state"] | "";
    String name = tname;
    if (name.indexOf("POSTPONED") >= 0 || name.indexOf("CANCEL") >= 0 || name.indexOf("SUSPENDED") >= 0 ||
        name.indexOf("FORFEIT") >= 0)
      return false;
    int period = comp["status"]["period"] | 0;
    String clock = comp["status"]["displayClock"] | "";
    String shortDetail = comp["status"]["type"]["shortDetail"] | "";
    String awayTeamId, homeTeamId;
    bool haveAway = false, haveHome = false;
    for (JsonVariantConst c : comp["competitors"].as<JsonArrayConst>()) {
      String ha = c["homeAway"] | "";
      String id = c["team"]["id"] | "";
      String ab = c["team"]["abbreviation"] | "?";
      String col = c["team"]["color"] | "";
      String alt = c["team"]["alternateColor"] | "";
      int sc = scoreOf(c["score"]);
      int rk = c["curatedRank"]["current"] | 99;
      if (rk > 25 || rk < 1) rk = 0;
      uint32_t color = boostLedColor(col, alt, ab, lg);
      if (ha == "home") {
        g.homeId = id; g.homeAbbr = ab; g.homeScore = sc; g.homeRank = rk; g.homeColor = color; haveHome = true;
      } else {
        g.awayId = id; g.awayAbbr = ab; g.awayScore = sc; g.awayRank = rk; g.awayColor = color; haveAway = true;
      }
    }
    if (!haveAway || !haveHome) return false;
    String poss = comp["situation"]["possession"] | "";
    if (poss.length()) g.possessionSide = poss == g.awayId ? 1 : (poss == g.homeId ? 2 : 0);
    const char* bn = comp["broadcasts"][0]["names"][0] | (const char*)nullptr;
    if (!bn) bn = comp["broadcasts"][0]["media"]["shortName"] | "";
    g.broadcast = bn;
    if (g.broadcast.length() > 6) g.broadcast = g.broadcast.substring(0, 6);

    String st = tstate;
    if (st == "pre") {
      g.state = GS_PRE;
      g.statusText = formatStart(g.startEpoch, now);
    } else if (st == "post") {
      g.state = GS_FINAL;
      g.statusText = "FINAL";
      if (lg != L_MLB && period > regulationPeriods(lg)) g.statusText = "FINAL/OT";
    } else {
      g.state = GS_LIVE;
      g.clockText = clock;
      if (name.indexOf("HALFTIME") >= 0) {
        g.state = GS_BREAK;
        g.isHalftime = true;
        g.statusText = "HALF";
      } else if (name.indexOf("END_PERIOD") >= 0) {
        g.state = GS_BREAK;
        g.statusText = "END " + periodLabel(lg, period);
      } else if (name.indexOf("DELAY") >= 0) {
        g.state = GS_BREAK;
        g.statusText = "DELAY";
      } else if (lg == L_MLB) {
        shortDetail.toUpperCase();
        g.statusText = shortDetail.substring(0, 10);
      } else {
        g.statusText = periodLabel(lg, period) + " " + clock;
      }
    }
    return true;
  }

  static bool teamMatches(const FavoriteTeam& f, const GameInfo& g) {
    return f.league == g.league && (f.teamId == g.awayId || f.teamId == g.homeId);
  }

  bool poll(const Settings& s, std::vector<GameInfo>& out) {
    using namespace SportsUtil;
    time_t now = time(nullptr);
    if (now < MIN_VALID_EPOCH) {
      lastError = "waiting for time sync";
      return false;
    }
    time_t y = now - 86400;
    struct tm ty, tt;
    localtime_r(&y, &ty);
    localtime_r(&now, &tt);
    char dToday[12], dYest[12];
    snprintf(dToday, sizeof(dToday), "%04d%02d%02d", tt.tm_year + 1900, tt.tm_mon + 1, tt.tm_mday);
    snprintf(dYest, sizeof(dYest), "%04d%02d%02d", ty.tm_year + 1900, ty.tm_mon + 1, ty.tm_mday);

    std::vector<GameInfo> all;
    int okCount = 0;
    for (int li = 0; li < L_COUNT; li++) {
      if (!s.leagueOn[li]) continue;
      // ESPN rejects date ranges: weekly sports use the default (current week); daily sports use two single-date calls.
      String urls[2];
      int nUrls = 1;
      String base = String("https://site.api.espn.com/apis/site/v2/sports/") + leagueInfo(li).path + "/scoreboard";
      if (li == L_NFL || li == L_CFB) {
        urls[0] = base + "?limit=100";
      } else {
        urls[0] = base + "?limit=100&dates=" + dToday;
        urls[1] = base + "?limit=100&dates=" + dYest;
        nUrls = 2;
      }
      for (int u = 0; u < nUrls; u++) {
        JsonDocument filter;
        { JsonObject o = filter["events"][0].to<JsonObject>(); buildEventFilter(o); }
        JsonDocument doc;
        if (!httpGetJson(urls[u], doc, filter)) continue;
        okCount++;
        for (JsonVariantConst ev : doc["events"].as<JsonArrayConst>()) {
          GameInfo g;
          if (parseEvent(ev, (LeagueId)li, g, now)) all.push_back(g);
        }
      }
    }

    // Prune stale favorite cache entries so removed favorites do not accumulate in RAM.
    favCache.erase(std::remove_if(favCache.begin(), favCache.end(), [&](const FavCache& c) {
      for (const auto& f : s.favorites) {
        if (c.key == String((int)f.league) + ":" + f.teamId) return false;
      }
      return true;
    }), favCache.end());

    // Favorites: guarantee their live/next game even if the default scoreboard omits it (UNI football etc).
    for (auto& f : s.favorites) {
      if (!s.leagueOn[f.league] || !isDigitsOnly(f.teamId)) continue;
      bool onBoard = false;
      for (auto& g : all)
        if (teamMatches(f, g) && g.state != GS_FINAL) onBoard = true;
      if (onBoard) continue;
      String key = String((int)f.league) + ":" + f.teamId;
      FavCache* fc = nullptr;
      for (auto& c : favCache)
        if (c.key == key) fc = &c;
      if (!fc) {
        favCache.push_back(FavCache());
        fc = &favCache.back();
        fc->key = key;
        fc->at = 0;
      }
      bool need = fc->at == 0 || millis() - fc->at > 600000;
      for (auto& g : fc->games)
        if (g.state != GS_FINAL && g.startEpoch <= now + 3 * 3600) need = true;
      if (need) {
        JsonDocument filter;
        { JsonObject o = filter["team"]["nextEvent"][0].to<JsonObject>(); buildEventFilter(o); }
        JsonDocument doc;
        String url = String("https://site.api.espn.com/apis/site/v2/sports/") + leagueInfo(f.league).path +
                     "/teams/" + f.teamId;
        if (httpGetJson(url, doc, filter)) {
          fc->games.clear();
          fc->at = millis();
          for (JsonVariantConst ev : doc["team"]["nextEvent"].as<JsonArrayConst>()) {
            GameInfo g;
            if (parseEvent(ev, f.league, g, now)) fc->games.push_back(g);
          }
          okCount++;
        }
      }
      for (auto& g : fc->games) all.push_back(g);
    }

    if (okCount == 0) {
      lastError = "no data (offline?)";
      return false;
    }
    lastError = "";

    // Dedupe by key (scoreboard entries come first).
    std::vector<GameInfo> uniq;
    for (auto& g : all) {
      bool dup = false;
      for (auto& u : uniq)
        if (u.key == g.key) { dup = true; break; }
      if (!dup) uniq.push_back(g);
    }

    std::vector<GameInfo> kept;
    for (auto& g : uniq) {
      for (auto& f : s.favorites)
        if (teamMatches(f, g)) g.isFavorite = true;
      if (g.state == GS_FINAL && g.startEpoch < now - 28 * 3600) continue;
      const LeagueInfo& li = leagueInfo(g.league);
      bool ranked = g.awayRank || g.homeRank;
      bool nat = isNationalBroadcast(g.broadcast);
      int p = 0;
      if (g.isFavorite) p += 1000;
      if (g.state == GS_LIVE || g.state == GS_BREAK) p += 300;
      if (g.awayRank && g.homeRank) p += 200;
      else if (ranked) p += 120;
      if (!li.college) p += 80;
      else if (nat) p += 50;
      if (!g.isFavorite && li.college && !ranked && !nat) continue;  // random college games: never show
      g.priority = p;
      // carry score-change / stale-clock tracking
      for (auto& o : prev) {
        if (o.key != g.key) continue;
        g.lastScoreChangeMs = o.lastScoreChangeMs;
        g.scoredSide = o.scoredSide;
        if (o.state != GS_PRE && (o.awayScore != g.awayScore || o.homeScore != g.homeScore)) {
          g.lastScoreChangeMs = millis();
          g.scoredSide = (g.awayScore != o.awayScore) ? 1 : 2;
        }
        if (g.state == GS_LIVE && o.clockText == g.clockText && g.clockText.length()) {
          g.staleClockPolls = o.staleClockPolls + 1;
          if (g.staleClockPolls >= 2) g.state = GS_BREAK;
        }
        break;
      }
      kept.push_back(g);
    }
    std::sort(kept.begin(), kept.end(), [](const GameInfo& a, const GameInfo& b) {
      if (a.priority != b.priority) return a.priority > b.priority;
      return a.startEpoch < b.startEpoch;
    });
    out.clear();
    int nonFav = 0;
    for (auto& g : kept) {
      if (!g.isFavorite) {
        if (nonFav >= s.maxGames) continue;
        nonFav++;
      }
      out.push_back(g);
    }
    prev = out;
    lastFetchMs = millis();
    logf("fetched %d games (%d kept)", (int)uniq.size(), (int)out.size());
    return true;
  }

  // Seconds to wait before next poll.
  static uint32_t nextPollMs(const std::vector<GameInfo>& games) {
    bool favLive = false, anyLive = false;
    for (auto& g : games)
      if (g.state == GS_LIVE || g.state == GS_BREAK) {
        anyLive = true;
        if (g.isFavorite) favLive = true;
      }
    return favLive ? 25000 : (anyLive ? 60000 : 300000);
  }
};
