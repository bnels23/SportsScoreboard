#pragma once
#include <ArduinoJson.h>
#include "Config.h"

inline void writeGamePriority(JsonObject obj, const GamePriority& rules) {
  obj["shareNfl"] = rules.shareNfl;
  JsonObject boost = obj["boost"].to<JsonObject>();
  for (int i = 0; i < L_COUNT; ++i) boost[leagueInfo(i).key] = rules.boost[i];
}

// Partial edits preserve the remaining choices, including disabled leagues.
inline bool readGamePriority(JsonVariantConst obj, GamePriority& rules) {
  if (obj.isUnbound()) return true;
  if (!obj.is<JsonObjectConst>()) return false;
  GamePriority next = rules;
  for (JsonPairConst field : obj.as<JsonObjectConst>()) {
    if (strEq(field.key().c_str(), "shareNfl")) {
      if (!field.value().is<bool>()) return false;
      next.shareNfl = field.value().as<bool>();
    } else if (strEq(field.key().c_str(), "boost")) {
      if (!field.value().is<JsonObjectConst>()) return false;
      for (JsonPairConst entry : field.value().as<JsonObjectConst>()) {
        int i = 0;
        while (i < L_COUNT && !strEq(entry.key().c_str(), leagueInfo(i).key)) ++i;
        if (i == L_COUNT || !entry.value().is<bool>()) return false;
        next.boost[i] = entry.value().as<bool>();
      }
    } else return false;
  }
  rules = next;
  return true;
}
