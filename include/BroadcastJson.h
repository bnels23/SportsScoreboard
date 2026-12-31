#pragma once
#include <ArduinoJson.h>
#include "Config.h"

inline void writeBroadcastSync(JsonObject obj, const BroadcastSettings& s) {
  obj["mode"] = s.mode == SyncMode::Automatic ? "auto" : s.mode == SyncMode::Custom ? "custom" : "off";
  obj["seconds"] = s.seconds;
  JsonArray rules = obj["rules"].to<JsonArray>();
  for (int i = 0; i < s.count; ++i) {
    const SyncRule& r = s.rules[i];
    JsonArray row = rules.add<JsonArray>();
    row.add(r.station);
    row.add(r.league == L_COUNT ? "*" : leagueInfo(r.league).key);
    row.add(r.seconds);
  }
}

inline bool validSyncSeconds(JsonVariantConst v) {
  return v.is<uint8_t>() && v.as<uint8_t>() <= MAX_SYNC_SECONDS;
}

// A sync section, when supplied, replaces the complete set atomically.
inline bool readBroadcastSync(JsonVariantConst obj, BroadcastSettings& dest) {
  BroadcastSettings next;
  const char* mode = obj["mode"] | "";
  if (strEq(mode, "off")) next.mode = SyncMode::Off;
  else if (strEq(mode, "custom")) next.mode = SyncMode::Custom;
  else if (strEq(mode, "auto")) next.mode = SyncMode::Automatic;
  else return false;
  if (!validSyncSeconds(obj["seconds"]) || !obj["rules"].is<JsonArrayConst>() ||
      obj["rules"].size() > MAX_SYNC_RULES) return false;
  next.seconds = obj["seconds"].as<uint8_t>();
  next.count = 0;
  for (JsonVariantConst row : obj["rules"].as<JsonArrayConst>()) {
    if (!row.is<JsonArrayConst>() || row.size() != 3 || !validSyncSeconds(row[2])) return false;
    const char* code = row[0] | "";
    const char* sport = row[1] | "";
    if (!*code || strlen(code) >= sizeof(SyncRule::station)) return false;
    if (!strEq(code, "*")) {
      for (const char* p = code; *p; ++p)
        if (!(*p >= 'A' && *p <= 'Z') && !(*p >= '0' && *p <= '9') && !strchr("+ -.", *p)) return false;
    }
    LeagueId league = L_COUNT;
    if (!strEq(sport, "*")) {
      for (int i = 0; i < L_COUNT; ++i)
        if (strEq(sport, leagueInfo(i).key)) league = (LeagueId)i;
      if (league == L_COUNT) return false;
    }
    for (int i = 0; i < next.count; ++i)
      if (next.rules[i].league == league && strEq(next.rules[i].station, code)) return false;
    SyncRule& r = next.rules[next.count++];
    copyStr(r.station, sizeof(r.station), code);
    r.league = league;
    r.seconds = row[2].as<uint8_t>();
  }
  dest = next;
  return true;
}

// Old firmware stored the same three rules and 15-second slider in both
// Auto and Custom. Only upgrade that exact preset from local storage.
// The next normal save marks the choice, including a switch back to 15.
inline void upgradeBroadcastPreset(JsonVariantConst stored, BroadcastSettings& s) {
  if (stored.isNull() || !stored["v"].isUnbound() || s.mode == SyncMode::Off || s.seconds != 15) return;
  const BroadcastSettings defaults;
  if (s.count != defaults.count) return;
  for (int i = 0; i < s.count; ++i) {
    const auto& rule = s.rules[i];
    const auto& original = defaults.rules[i];
    if (!strEq(rule.station, original.station) || rule.league != original.league ||
        rule.seconds != original.seconds) return;
  }
  s = defaults;
}
