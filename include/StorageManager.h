#pragma once
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <esp_system.h>
#include "Config.h"
#include "BroadcastJson.h"
#include "PriorityJson.h"
#include "WifiProfiles.h"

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
  writeBroadcastSync(d["broadcastSync"].to<JsonObject>(), s.broadcastSync);
  writeGamePriority(d["gamePriority"].to<JsonObject>(), s.gamePriority);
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
inline bool settingsFromJson(Settings& s, JsonVariantConst d, bool remote) {
  if (!remote && !readGamePriority(d["gamePriority"], s.gamePriority)) return false;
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
      if (li >= 0 && li != L_PGA && isValidTeamId(idRaw) && s.favorites.size() < 40) {
        s.favorites.push_back({(LeagueId)li, String(idRaw), ab});
      }
    }
  }
  return remote || d["broadcastSync"].isUnbound() || readBroadcastSync(d["broadcastSync"], s.broadcastSync);
}

inline void loadStoredSettings(Settings& s, JsonVariantConst d) {
  s.configVersion = d["configVersion"] | 0;
  if (settingsFromJson(s, d, false)) upgradeBroadcastPreset(d["broadcastSync"], s.broadcastSync);
  if (!d["userCustomized"].is<bool>()) s.userCustomized = true;
}

class StorageManager {
 public:

  void begin() {
    // Settings and WiFi live in NVS; mount LittleFS lazily only if legacy migration is needed.
  }

  Settings load() {
    Preferences prefs;
    Settings s = defaultSettings();
    // Primary storage: ESP-IDF NVS (CRC-protected, atomic, fast — same rock-solid store as WiFi creds).
    if (prefs.begin("cfg", true)) {
      String raw = prefs.isKey("json") ? prefs.getString("json", "") : String();
      prefs.end();
      if (raw.length() > 2) {
        JsonDocument d;
        if (!deserializeJson(d, raw)) {
          loadStoredSettings(s, d);
          logf("settings loaded from NVS (%d favs, host=%s)", (int)s.favorites.size(), s.hostname.c_str());
          return s;
        }
        logf("NVS settings corrupt, checking LittleFS");
      }
    }
    // One-time migration from legacy LittleFS /settings.json (preserves existing boards seamlessly).
    if (!LittleFS.begin(true)) {
      logf("LittleFS mount failed");
      return s;
    }
    File f = LittleFS.open("/settings.json", "r");
    if (!f) {
      LittleFS.end();
      return s;
    }
    JsonDocument d;
    bool ok = !deserializeJson(d, f);
    f.close();
    LittleFS.end();
    if (ok) {
      loadStoredSettings(s, d);
      logf("migrating settings from LittleFS to NVS (%d favs)", (int)s.favorites.size());
      save(s);
    } else {
      logf("settings.json corrupt, using defaults");
    }
    return s;
  }

  bool save(const Settings& s) {
    Preferences prefs;
    JsonDocument d;
    settingsToJson(s, d);
    d["broadcastSync"]["v"] = 2;
    String out;
    if (d.overflowed()) return false;
    size_t expected = measureJson(d);
    if (!out.reserve(expected)) return false;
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

  // Credentials are kept in one bounded NVS record. The legacy single-network
  // keys are read once and migrated without discarding the saved network.
  bool getWifiProfiles(WifiProfiles& out) {
    Preferences prefs;
    out.clear();
    // A missing namespace is normal on a new board. Treat it as an empty list
    // so the first setup-mode save can create the namespace.
    if (!prefs.begin("wifi", true)) return true;
    size_t stored = prefs.isKey("profiles") ? prefs.getBytesLength("profiles") : 0;
    bool loaded = stored == sizeof(out) &&
                  prefs.getBytes("profiles", &out, sizeof(out)) == sizeof(out) && out.valid();
    String legacySsid, legacyPass;
    if (stored && !loaded) { prefs.end(); out.clear(); return false; }
    if (!loaded) {
      String pair = prefs.isKey("network") ? prefs.getString("network", "") : String();
      if (pair.length() > 1 && (uint8_t)pair[0] <= 32 &&
          pair.length() >= 1U + (uint8_t)pair[0]) {
        size_t boundary = 1 + (uint8_t)pair[0];
        legacySsid = pair.substring(1, boundary);
        legacyPass = pair.substring(boundary);
      } else {
        legacySsid = prefs.getString("ssid", "");
        legacyPass = prefs.getString("pass", "");
      }
    }
    prefs.end();

    if (loaded) return true;
    out.clear();
    if (!legacySsid.length()) return true;
    if (!out.remember(legacySsid.c_str(), legacyPass.c_str())) return false;
    // Keep working with migrated credentials even if this one-time NVS rewrite
    // fails. The legacy keys remain available to retry migration next boot.
    saveWifiProfiles(out, true);
    return true;
  }

  bool saveWifiProfiles(const WifiProfiles& profiles, bool migrating = false) {
    Preferences prefs;
    if (!profiles.valid() || !prefs.begin("wifi", false)) return false;
    WifiProfiles verify;
    size_t written = prefs.putBytes("profiles", &profiles, sizeof(profiles));
    size_t read = prefs.getBytes("profiles", &verify, sizeof(verify));
    bool ok = written == sizeof(profiles) && read == sizeof(verify) &&
              memcmp(&profiles, &verify, sizeof(profiles)) == 0 && verify.valid();
    // Keep the old single entry for firmware rollback until the network list changes.
    if (ok && !migrating) {
      if (prefs.isKey("network")) prefs.remove("network");
      if (prefs.isKey("ssid")) prefs.remove("ssid");
      if (prefs.isKey("pass")) prefs.remove("pass");
    }
    prefs.end();
    return ok;
  }

  // Stage a candidate separately. A typo never replaces a working password.
  bool setWifi(const String& ssid, const String& pass) {
    Preferences prefs;
    WifiProfiles profiles;
    if (!getWifiProfiles(profiles) || !profiles.remember(ssid.c_str(), pass.c_str())) return false;
    if (!prefs.begin("wifi", false)) return false;
    bool ok = prefs.putBytes("trial", &profiles.entries[0], sizeof(WifiProfile)) == sizeof(WifiProfile);
    prefs.end();
    return ok;
  }

  bool wifiTrial(WifiProfile& trial) {
    Preferences prefs;
    if (!prefs.begin("wifi", true)) return false;
    bool ok = prefs.isKey("trial") && prefs.getBytes("trial", &trial, sizeof(trial)) == sizeof(trial);
    prefs.end();
    return ok && trial.ssid[0] && !trial.ssid[32] && !trial.pass[63];
  }

  void clearTrial() {
    Preferences prefs;
    if (!prefs.begin("wifi", false)) return;
    prefs.remove("trial");
    prefs.end();
  }

  // Preserve the active network at slot zero. This only frees a remembered
  // network that is not currently in use.
  bool forgetWifi(const String& ssid) {
    WifiProfiles profiles;
    if (!getWifiProfiles(profiles) || !profiles.count) return false;
    uint8_t index = profiles.count;
    for (uint8_t i = 1; i < profiles.count; ++i) {
      if (ssid == profiles.entries[i].ssid) { index = i; break; }
    }
    if (index >= profiles.count) return false;
    for (uint8_t i = index; i + 1 < profiles.count; ++i) {
      profiles.entries[i] = profiles.entries[i + 1];
    }
    memset(&profiles.entries[--profiles.count], 0, sizeof(WifiProfile));
    return saveWifiProfiles(profiles);
  }

  // Fast-boot AP channel + BSSID hint (separate NVS namespace; skips flash writes when unchanged).
  bool getWifiHint(WifiFastHint& out) {
    out.clear();
    Preferences prefs;
    if (!prefs.begin("cache", true)) return false;
    bool ok = prefs.isKey("whint") && prefs.getBytesLength("whint") == sizeof(out) &&
              prefs.getBytes("whint", &out, sizeof(out)) == sizeof(out) && out.valid();
    prefs.end();
    if (!ok) out.clear();
    return ok;
  }

  void saveWifiHint(const char* ssid, uint8_t channel, const uint8_t* bssid) {
    WifiFastHint next{};
    if (!next.set(ssid, channel, bssid)) return;
    WifiFastHint cur{};
    if (getWifiHint(cur) && memcmp(&cur, &next, sizeof(next)) == 0) return;
    Preferences prefs;
    if (!prefs.begin("cache", false)) return;
    prefs.putBytes("whint", &next, sizeof(next));
    prefs.end();
  }

  // Compact cached college conference IDs ("league:teamId=groupId,...") to skip boot /teams lookups.
  String loadFavGroups() {
    Preferences prefs;
    if (!prefs.begin("cache", true)) return String();
    String out = prefs.isKey("fgrp") ? prefs.getString("fgrp", "") : String();
    prefs.end();
    return out;
  }

  void saveFavGroups(const String& encoded) {
    if (encoded.length() > 1024) return;
    if (loadFavGroups() == encoded) return;
    Preferences prefs;
    if (!prefs.begin("cache", false)) return;
    if (encoded.length()) prefs.putString("fgrp", encoded);
    else if (prefs.isKey("fgrp")) prefs.remove("fgrp");
    prefs.end();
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
