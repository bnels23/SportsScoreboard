#pragma once
#include <ArduinoJson.h>
#include "Golf.h"

// The Games queue and /api/frame must see the same broadcast-delayed standings.
inline size_t writeGolfGame(const GameInfo& g, const char* state, char* dest, size_t capacity) {
  JsonDocument doc;
  doc["key"] = g.key;
  doc["league"] = leagueInfo(L_PGA).tag;
  doc["tournament"] = g.golf.tournament;
  doc["tier"] = Golf::tierName(g.golf.tier);
  doc["round"] = g.period;
  doc["status"] = g.statusText;
  doc["state"] = state;
  doc["fav"] = false;
  doc["primetime"] = g.isPrimetime;
  doc["priority"] = g.priority;
  doc["broadcast"] = g.broadcast;
  doc["syncDelaySec"] = g.syncDelaySec;
  doc["syncing"] = g.syncing;
  auto leaders = doc["leaders"].to<JsonArray>();
  if (!g.syncing && g.state != GS_PRE) {
    for (const auto& row : g.golf.scores.rows) {
      if (!row.name[0]) break;
      char total[5], thru[4];
      Golf::total(total, row.score, g.golf.matchPlay);
      Golf::thru(thru, row.holes);
      auto player = leaders.add<JsonObject>();
      player["name"] = row.name;
      player["score"] = total;
      player["thru"] = thru;
    }
  }
  if (doc.overflowed() || measureJson(doc) >= capacity) return 0;
  return serializeJson(doc, dest, capacity);
}
