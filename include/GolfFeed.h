#pragma once
#include <ArduinoJson.h>
#include "Golf.h"

namespace Golf {
// ArduinoJson's filter still allocates every array element. Keep one overall
// competition (the Ryder Cup also lists 28 matches), its first three players
// in ESPN order, and a count in place of each round's hole array. Consume the
// rest of the stream for status and any second tournament on the same dates.
template<class Source>
class LeadersReader {
  Source& source;
  bool quoted = false, escaped = false;
  const char* match = nullptr;
  enum { Outside, Key, Colon } state = Outside;
  int depth = 0, competitions = 0, players = 0, skipping = 0, holes = 0;
  int playerCount = 0, posted = 0, pendingDigit = 0;

  const char* wantedKey() const {
    if (skipping) return nullptr;
    if (holes) return depth == holes + 1 ? "value" : nullptr;
    // Player object -> rounds array -> round object -> individual holes.
    if (players) return depth == players + 3 ? "linescores" : nullptr;
    if (competitions) return depth == competitions + 1 ? "competitors" : nullptr;
    return "competitions";
  }

 public:
  explicit LeadersReader(Source& input) : source(input) {}
  int read() {
    if (pendingDigit) { int c = pendingDigit; pendingDigit = 0; return c; }
    for (;;) {
      int c = source.read();
      if (c < 0) return -1;
      if (quoted) {
        if (escaped) escaped = false;
        else if (c == '\\') { escaped = true; match = nullptr; }
        else if (c == '"') {
          quoted = false;
          if (match && !*match) state = Key;
        } else if (match && *match == c) ++match;
        else match = nullptr;
      } else if (c == '"') {
        quoted = true;
        match = wantedKey();
        state = Outside;
      } else if (!isspace(c)) {
        // A positive stroke count means a posted hole, including a start
        // on the back nine. ESPN leaves unplayed holes empty or at zero.
        if (holes && state == Colon && c >= '1' && c <= '9' && posted < 18) ++posted;
        if (c == '{' || c == '[') {
          if (++depth > 24) return -1;
          if (c == '[' && state == Colon && !holes) {
            if (!competitions) competitions = depth;
            else if (!players) { players = depth; playerCount = 1; }
            else { holes = depth; posted = 0; }
          }
        } else if (c == '}' || c == ']') {
          if (depth <= 0) return -1;
          if (depth == skipping) skipping = 0;
          if (depth == players) players = 0;
          if (depth == competitions) competitions = 0;
          if (depth == holes) {
            if (c != ']') return -1;
            holes = 0;
            if (posted >= 10) pendingDigit = '0' + posted % 10;
            c = '0' + (posted >= 10 ? 1 : posted);
          }
          --depth;
        } else if (c == ',' && depth && !skipping) {
          if (depth == competitions || (depth == players && ++playerCount > 3)) skipping = depth;
        }
        state = state == Key && c == ':' ? Colon : Outside;
      }
      if (!skipping && !holes) return c;
    }
  }
};

inline void buildFilter(JsonObject event) {
  event["id"] = true;
  event["name"] = true;
  event["date"] = true;
  event["endDate"] = true;
  event["status"]["type"]["state"] = true;
  JsonObject c = event["competitions"][0].to<JsonObject>();
  c["status"]["period"] = true;
  c["status"]["type"]["name"] = true;
  c["status"]["type"]["state"] = true;
  c["status"]["type"]["shortDetail"] = true;
  c["broadcasts"][0]["names"][0] = true;
  JsonObject p = c["competitors"][0].to<JsonObject>();
  p["athlete"]["lastName"] = true;
  p["athlete"]["shortName"] = true;
  p["athlete"]["displayName"] = true;
  p["team"]["displayName"] = true;
  p["score"] = true;
  p["linescores"][0]["period"] = true;
  p["linescores"][0]["linescores"] = true; // posted hole count from LeadersReader
}

// Keep compound surnames from "R. McIlroy" and "E. van Rooyen". Normalize
// common Latin accents for the two ASCII bitmap fonts on the board.
inline void label(char* dst, size_t size, const char* raw) {
  size_t n = 0;
  const auto* s = reinterpret_cast<const unsigned char*>(raw);
  while (*s && n + 1 < size) {
    unsigned char ch = *s++;
    if (ch == 0xc3 && *s >= 0x80 && *s <= 0xbf) {
      static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPSaaaaaaaceeeeiiiidnooooo/ouuuuypy";
      ch = latin[*s++ - 0x80];
    } else if (ch == 0xc5 && *s) {
      const int code = *s++;
      ch = code == 0x81 || code == 0x82 ? 'L' : code == 0xa0 || code == 0xa1 ? 'S' : 0;
    }
    if (ch < 128 && (isalnum(ch) || ch == '-' || ch == '/' || (ch == ' ' && n)))
      dst[n++] = (char)ch;
  }
  while (n && dst[n-1] == ' ') --n;
  dst[n] = 0;
}

inline const char* surname(JsonVariantConst p) {
  auto a = p["athlete"];
  if (const char* last = a["lastName"]) return last;
  if (const char* shortName = a["shortName"]) {
    const char* initial = strstr(shortName, ". ");
    return initial ? initial + 2 : shortName;
  }
  if (const char* full = a["displayName"]) {
    const char* space = strrchr(full, ' ');
    return space ? space + 1 : full;
  }
  return p["team"]["displayName"] | "";
}

inline bool readScore(JsonVariantConst raw, int8_t& score, bool matchPlay) {
  if (raw.is<JsonObjectConst>()) raw = raw["displayValue"];
  const char* str = raw.as<const char*>();
  if (strEq(str, "E") || strEq(str, "EVEN")) { score = 0; return true; }
  if (!str && !raw.is<float>()) return false;
  char* end = nullptr;
  double v = str ? strtod(str, &end) : raw.as<double>();
  if (str && (end == str || *end)) return false;
  if (matchPlay) v *= 2;  // team match points may include a half
  if (!(v >= (matchPlay ? 0 : -99) && v <= 99) || v != (int)v) return false;
  score = (int8_t)v;
  return true;
}

// Dates in the golf feed describe tournament days (often midnight ET),
// not tee times. Use the board's local calendar day for rotation and expiry.
inline time_t localDay(const char* date) {
  int y,m,d;
  if (!date || sscanf(date, "%4d-%2d-%2d", &y, &m, &d) != 3 || y < 2020 || y > 2099 ||
      m < 1 || m > 12 || d < 1 || d > 31) return 0;
  tm t = {};
  t.tm_year = y-1900; t.tm_mon = m-1; t.tm_mday = d; t.tm_hour = 12; t.tm_isdst = -1;
  return mktime(&t);
}

inline bool parse(JsonVariantConst event, GameInfo& g, time_t now) {
  const char* id = event["id"] | "";
  const char* title = event["name"] | "";
  const auto c = event["competitions"][0];
  if (c.isNull() || !*title || !*id || strlen(id) >= sizeof(g.eventId) || strspn(id, "0123456789") != strlen(id)) return false;
  auto type = c["status"]["type"];
  const char* state = type["state"] | (event["status"]["type"]["state"] | "");
  const char* kind = type["name"] | "";
  const char* detail = type["shortDetail"] | "";
  if (strstr(kind, "CANCEL") || strstr(kind, "POSTPON") ||
      !(strEq(state, "in") || strEq(state, "pre") || strEq(state, "post"))) return false;

  g = GameInfo();
  g.league = L_PGA;
  g.golf = GolfBoard{};
  g.observedMs = millis();
  copyStr(g.eventId, sizeof(g.eventId), id);
  snprintf(g.key, sizeof(g.key), "%d:%s", (int)L_PGA, id);
  g.golf.tier = classify(title);
  g.golf.matchPlay = strstr(title, "Ryder Cup") || strstr(title, "Presidents Cup");
  // Drop the sponsor suffix before shortening long names. Avoid ending
  // the UTF-8 string midway through a character in the portal response.
  size_t len = strlen(title);
  if (len >= sizeof(g.golf.tournament)) {
    if (const char* suffix = strstr(title, " presented by ")) len = suffix - title;
    else if (const char* suffix = strstr(title, " pres. by ")) len = suffix - title;
    if (len >= sizeof(g.golf.tournament)) len = sizeof(g.golf.tournament) - 1;
    while (len && ((unsigned char)title[len] & 0xc0) == 0x80) --len;
  }
  memcpy(g.golf.tournament, title, len);
  g.period = constrain(c["status"]["period"] | 1, 1, 9);
  bool paused = strstr(kind, "SUSPEND") || strstr(kind, "DELAY") || strstr(kind, "END_ROUND") ||
                strstr(kind, "END_OF_ROUND") || strstr(detail, "Suspended") || strstr(detail, "Complete");
  g.state = strEq(state,"post") ? GS_FINAL : strEq(state,"pre") ? GS_PRE : paused ? GS_BREAK : GS_LIVE;
  g.startEpoch = localDay(event[g.state == GS_FINAL ? "endDate" : "date"] | "");
  if (g.startEpoch <= MIN_VALID_EPOCH) g.startEpoch = now;
  if (g.state == GS_PRE) {
    tm t = {}, today = {};
    localtime_r(&g.startEpoch, &t);
    localtime_r(&now, &today);
    copyStr(g.statusText, sizeof(g.statusText), t.tm_yday == today.tm_yday ? "TODAY" : "TOMORROW");
  }
  else if (g.state == GS_FINAL) copyStr(g.statusText, sizeof(g.statusText), "Final");
  else if (g.period > 4 && g.state == GS_LIVE) copyStr(g.statusText, sizeof(g.statusText), "Playoff");
  else snprintf(g.statusText, sizeof(g.statusText), "R%d%s", g.period, g.state == GS_BREAK ? " break" : "");
  g.isPrimetime = g.golf.tier != GolfTier::Regular;
  g.priority = priority(g);
  if (g.state == GS_PRE) return true;
  int count = 0;
  for (JsonVariantConst p : c["competitors"].as<JsonArrayConst>()) {
    GolfRow row = {};
    label(row.name, sizeof(row.name), surname(p));
    if (!row.name[0] || !readScore(p["score"], row.score, g.golf.matchPlay)) continue;
    if (g.state == GS_FINAL) row.holes = 18;
    else {
      for (JsonVariantConst round : p["linescores"].as<JsonArrayConst>()) {
        if ((round["period"] | 0) != g.period) continue;
        row.holes = round["linescores"] | 0;
        break;
      }
    }
    g.golf.scores.rows[count++] = row;
    if (count == 3) break;
  }
  if (g.golf.matchPlay && count == 2 && g.golf.scores.rows[0].score < g.golf.scores.rows[1].score)
    std::swap(g.golf.scores.rows[0], g.golf.scores.rows[1]);
  return count > 0;
}
}  // namespace Golf
