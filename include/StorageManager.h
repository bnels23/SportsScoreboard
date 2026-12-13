#pragma once
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <esp_system.h>
#include "Config.h"

inline int leagueFromKey(const char* k) {
  for (int i = 0; i < L_COUNT; i++)
    if (strcasecmp(k, leagueInfo(i).key) == 0) return i;
  return -1;
}

inline bool isSafeAscii(const char* s, size_t minLen, size_t maxLen) {
  if (!s) return false;
  size_t n = strlen(s);
  if (n < minLen || n > maxLen) return false;
  for (size_t i = 0; i < n; i++) {
    uint8_t c = (uint8_t)s[i];
    if (c < 0x20 || c > 0x7E) return false;
  }
  return true;
}

inline bool isValidTeamId(const char* s) {
  if (!s) return false;
  size_t n = strlen(s);
  if (n < 1 || n > 12) return false;
  for (size_t i = 0; i < n; i++) {
    if (s[i] < '0' || s[i] > '9') return false;
  }
  return true;
}

inline String sanitizeAbbr(const char* s) {
  String out;
  if (!s) return out;
  for (size_t i = 0; s[i] && out.length() < 6; i++) {
    uint8_t c = (uint8_t)s[i];
    if (c >= 0x20 && c <= 0x7E) out += (char)c;
  }
  out.trim();
  return out;
}

inline String sanitizeHostname(const char* s) {
  String out;
  if (s) {
    for (size_t i = 0; s[i] && out.length() < 24; i++) {
      char c = s[i];
      if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
      if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') {
        if (c == '-' && out.length() == 0) continue;
        out += c;
      }
    }
    while (out.length() && out[out.length() - 1] == '-') out = out.substring(0, out.length() - 1);
  }
  return out.length() ? out : String("scoreboard");
}

inline int parseHHMM(const char* s, int fallback) {
  int h, m;
  if (s && sscanf(s, "%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60) return h * 60 + m;
  return fallback;
}
inline String fmtHHMM(int mins) {
  char b[8];
  snprintf(b, sizeof(b), "%02d:%02d", mins / 60, mins % 60);
  return String(b);
}

inline void settingsToJson(const Settings& s, JsonDocument& d) {
  d["configVersion"] = s.configVersion;
  d["userCustomized"] = s.userCustomized;
  d["brightness"] = constrain(s.brightness, MIN_BRIGHTNESS, MAX_BRIGHTNESS);
  d["rotationSec"] = s.rotationSec;
  d["maxGames"] = constrain(s.maxGames, MIN_GAMES, MAX_NONFAV_GAMES);
  d["collegeScope"] = (int)s.collegeScope;
  d["prefConfMask"] = (int)s.prefConfMask;
  d["quietHoursEnabled"] = s.quietHoursEnabled;
  d["quietStart"] = fmtHHMM(s.quietStartMin);
  d["quietEnd"] = fmtHHMM(s.quietEndMin);
  d["dimModeEnabled"] = s.dimModeEnabled;
  d["dimStart"] = fmtHHMM(s.dimStartMin);
  d["dimEnd"] = fmtHHMM(s.dimEndMin);
  d["dimBrightness"] = constrain(s.dimBrightness, MIN_BRIGHTNESS, MAX_BRIGHTNESS);
  d["hostname"] = s.hostname;
  d["tz"] = s.tzPosix;
  d["autoRemoteSync"] = s.autoRemoteSync;
  JsonObject l = d["leagues"].to<JsonObject>();
  for (int i = 0; i < L_COUNT; i++) l[leagueInfo(i).key] = s.leagueOn[i];
  {
    uint8_t ord[L_COUNT];
    memcpy(ord, s.leagueOrder, L_COUNT);
    normalizeLeagueOrder(ord);
    JsonArray lo = d["leagueOrder"].to<JsonArray>();
    for (int i = 0; i < L_COUNT; i++) lo.add(leagueInfo(ord[i]).key);
  }
  JsonArray f = d["favorites"].to<JsonArray>();
  for (auto& t : s.favorites) {
    JsonObject o = f.add<JsonObject>();
    o["l"] = leagueInfo(t.league).key;
    o["id"] = t.teamId;
    o["abbr"] = t.abbr;
  }
}

// remote=true: only the fields accepted from GitHub (never wifi).
inline void settingsFromJson(Settings& s, JsonVariantConst d, bool remote) {
  if (d["configVersion"].is<int>() && !remote) s.configVersion = d["configVersion"];
  if (d["userCustomized"].is<bool>() && !remote) s.userCustomized = d["userCustomized"];
  if (d["brightness"].is<int>()) s.brightness = constrain((int)d["brightness"], MIN_BRIGHTNESS, MAX_BRIGHTNESS);
  if (d["rotationSec"].is<int>()) s.rotationSec = constrain((int)d["rotationSec"], 3, 30);
  if (d["maxGames"].is<int>()) s.maxGames = constrain((int)d["maxGames"], MIN_GAMES, MAX_NONFAV_GAMES);
  if (d["collegeScope"].is<int>()) s.collegeScope = (uint8_t)constrain((int)d["collegeScope"], 0, 1);
  if (d["prefConfMask"].is<int>()) s.prefConfMask = (uint8_t)((int)d["prefConfMask"] & 0x1F);
  if (d["quietHoursEnabled"].is<bool>()) s.quietHoursEnabled = d["quietHoursEnabled"];
  if (d["quietStart"].is<const char*>()) s.quietStartMin = parseHHMM(d["quietStart"], s.quietStartMin);
  if (d["quietEnd"].is<const char*>()) s.quietEndMin = parseHHMM(d["quietEnd"], s.quietEndMin);
  if (d["dimModeEnabled"].is<bool>()) s.dimModeEnabled = d["dimModeEnabled"];
  if (d["dimStart"].is<const char*>()) s.dimStartMin = parseHHMM(d["dimStart"], s.dimStartMin);
  if (d["dimEnd"].is<const char*>()) s.dimEndMin = parseHHMM(d["dimEnd"], s.dimEndMin);
  if (d["dimBrightness"].is<int>()) s.dimBrightness = constrain((int)d["dimBrightness"], MIN_BRIGHTNESS, MAX_BRIGHTNESS);
  if (d["tz"].is<const char*>() && isSafeAscii(d["tz"], 3, 64)) s.tzPosix = d["tz"].as<String>();
  if (!remote) {
    if (d["autoRemoteSync"].is<bool>()) s.autoRemoteSync = d["autoRemoteSync"];
    if (d["hostname"].is<const char*>()) s.hostname = sanitizeHostname(d["hostname"]);
  }
  if (d["leagues"].is<JsonObjectConst>()) {
    for (JsonPairConst kv : d["leagues"].as<JsonObjectConst>()) {
      int i = leagueFromKey(kv.key().c_str());
      if (i >= 0 && kv.value().is<bool>()) s.leagueOn[i] = kv.value();
    }
  }
  if (d["leagueOrder"].is<JsonArrayConst>()) {
    uint8_t ord[L_COUNT];
    int n = 0;
    for (JsonVariantConst v : d["leagueOrder"].as<JsonArrayConst>()) {
      if (n >= L_COUNT) break;
      int li = leagueFromKey(v | "");
      ord[n++] = (li >= 0) ? (uint8_t)li : (uint8_t)255;
    }
    for (; n < L_COUNT; n++) ord[n] = 255;
    normalizeLeagueOrder(ord);
    memcpy(s.leagueOrder, ord, L_COUNT);
  }
  normalizeLeagueOrder(s.leagueOrder);
  if (d["favorites"].is<JsonArrayConst>()) {
    s.favorites.clear();
    for (JsonVariantConst v : d["favorites"].as<JsonArrayConst>()) {
      int li = leagueFromKey(v["l"] | "");
      const char* idRaw = v["id"] | "";
      String ab = sanitizeAbbr(v["abbr"] | "");
      if (li >= 0 && isValidTeamId(idRaw) && s.favorites.size() < 40) {
        s.favorites.push_back({(LeagueId)li, String(idRaw), ab});
      }
    }
  }
}

class StorageManager {
 public:
  Preferences prefs;

  void begin() {
    if (!LittleFS.begin(true)) logf("LittleFS mount failed");
  }

  Settings load() {
    Settings s = defaultSettings();
    // Primary storage: ESP-IDF NVS (CRC-protected, atomic, fast — same rock-solid store as WiFi creds).
    prefs.begin("cfg", true);
    String raw = prefs.getString("json", "");
    prefs.end();
    if (raw.length() > 2) {
      JsonDocument d;
      if (!deserializeJson(d, raw)) {
        s.configVersion = d["configVersion"] | 0;
        settingsFromJson(s, d, false);
        if (!d["userCustomized"].is<bool>()) s.userCustomized = true;
        logf("settings loaded from NVS (%d favs, host=%s)", (int)s.favorites.size(), s.hostname.c_str());
        return s;
      }
      logf("NVS settings corrupt, checking LittleFS");
    }
    // One-time migration from legacy LittleFS /settings.json (preserves existing boards seamlessly).
    File f = LittleFS.open("/settings.json", "r");
    if (!f) return s;
    JsonDocument d;
    bool ok = !deserializeJson(d, f);
    f.close();
    if (ok) {
      s.configVersion = d["configVersion"] | 0;
      settingsFromJson(s, d, false);
      if (!d["userCustomized"].is<bool>()) s.userCustomized = true;
      logf("migrating settings from LittleFS to NVS (%d favs)", (int)s.favorites.size());
      save(s);
    } else {
      logf("settings.json corrupt, using defaults");
    }
    return s;
  }

  bool save(const Settings& s) {
    JsonDocument d;
    settingsToJson(s, d);
    String out;
    out.reserve(1024);
    if (d.overflowed()) return false;
    size_t expected = measureJson(d);
    size_t n = serializeJson(d, out);
    if (n != expected) return false;
    d.clear();
    if (n == 0 || n != out.length() || out.length() > 3800) {
      logf("settings serialize failed (len=%u)", (unsigned)out.length());
      return false;
    }
    prefs.begin("cfg", false);
    size_t written = prefs.putString("json", out);
    String verify = prefs.getString("json", "");
    prefs.end();
    if (written == 0 || verify != out) {
      logf("NVS settings write/verify failed (w=%u, len=%u, vlen=%u)", (unsigned)written, (unsigned)out.length(),
           (unsigned)verify.length());
      return false;
    }
    return true;
  }

  // A single NVS value keeps the SSID and password in the same atomic commit.
  // Existing installations keep using their original keys until the first successful save.
  bool getWifi(String& ssid, String& pass) {
    if (!prefs.begin("wifi", true)) return false;
    String pair = prefs.isKey("network") ? prefs.getString("network", "") : String();
    if (pair.length() > 1 && (uint8_t)pair[0] <= 32 && pair.length() >= 1U + (uint8_t)pair[0]) {
      size_t boundary = 1 + (uint8_t)pair[0];
      ssid = pair.substring(1, boundary);
      pass = pair.substring(boundary);
    } else {
      ssid = prefs.getString("ssid", "");
      pass = prefs.getString("pass", "");
    }
    prefs.end();
    return ssid.length() > 0;
  }

  bool setWifi(const String& ssid, const String& pass) {
    String pair;
    if (!pair.reserve(1 + ssid.length() + pass.length())) return false;
    pair += (char)ssid.length();
    pair += ssid;
    pair += pass;
    if (pair.length() != 1 + ssid.length() + pass.length() || !prefs.begin("wifi", false)) return false;
    bool ok = prefs.putString("network", pair) == pair.length() && prefs.getString("network", "") == pair;
    if (ok) {
      if (prefs.isKey("ssid")) prefs.remove("ssid");
      if (prefs.isKey("pass")) prefs.remove("pass");
    }
    prefs.end();
    return ok;
  }

  // Returns true when applied. Never overwrites a user-customized board unless forced.
  // Caller must hold the global lock.
  bool applyRemoteConfig(Settings& s, JsonVariantConst doc, bool force = false) {
    if (!force && s.userCustomized) return false;
    int rv = doc["configVersion"] | 0;
    if (!force && rv <= s.configVersion) return false;
    Settings staged = s;
    settingsFromJson(staged, doc, true);
    staged.configVersion = rv;
    if (force) staged.userCustomized = false;
    if (!save(staged)) return false;
    s = std::move(staged);
    return true;
  }
};
