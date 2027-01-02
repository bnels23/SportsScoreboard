#pragma once
#include "Config.h"

struct TeamLedColors {
  uint32_t primary, secondary;
};

namespace TeamColors {
// ESPN college sports share school IDs. Pro leagues reuse the same numbers.
// Keep the table in flash and avoid String allocations in the fetch loop.
struct Entry {
  uint32_t key, primary, secondary;
};

inline const Entry* lookup(LeagueId league, const char* id) {
  static const Entry table[] = {
#include "TeamPalette.inc"
  };
  if (!id || !*id || league >= L_COUNT) return nullptr;
  uint32_t number = 0;
  for (; *id; ++id) {
    if (*id < '0' || *id > '9') return nullptr;
    number = number * 10 + (*id - '0');
    if (number > 0xFFFFFF) return nullptr;
  }
  const auto group = leagueInfo(league).college ? L_CFB : league;
  const uint32_t key = (uint32_t(group) << 24) | number;
  size_t lo = 0, hi = sizeof(table) / sizeof(table[0]);
  while (lo < hi) {
    const size_t mid = lo + (hi - lo) / 2;
    if (table[mid].key == key) return &table[mid];
    if (table[mid].key < key) lo = mid + 1;
    else hi = mid;
  }
  return nullptr;
}

inline uint32_t parse(const char* hex) {
  if (!hex) return 0;
  for (int i = 0; i < 6; ++i)
    if (!isxdigit((unsigned char)hex[i])) return 0;
  return hex[6] ? 0 : strtoul(hex, nullptr, 16);
}

// Scale all channels by the same factor. The narrow strokes of a 5x7
// abbreviation need a little more light than the solid pair of stripes.
inline uint32_t liftTo(uint32_t rgb, int target) {
  const int r = rgb >> 16, g = (rgb >> 8) & 255, b = rgb & 255;
  const int peak = max(r, max(g, b));
  if (!peak || peak >= target) return rgb;
  auto lift = [peak, target](int channel) { return (channel * target + peak / 2) / peak; };
  return (lift(r) << 16) | (lift(g) << 8) | lift(b);
}

inline uint32_t led(uint32_t rgb) {
  const int r = rgb >> 16, g = (rgb >> 8) & 255, b = rgb & 255;
  const int peak = max(r, max(g, b));
  // Only match near-neutral print blacks. Preserve even very dark navy.
  if (peak <= 48 && peak - min(r, min(g, b)) <= 10) return LED_TEAM_BLACK;
  return liftTo(rgb, 120);
}

inline uint32_t label(uint32_t primary) { return liftTo(primary, 160); }
}  // namespace TeamColors

inline TeamLedColors teamLedColors(LeagueId league, const char* id,
                                   const char* primaryHex = "", const char* alternateHex = "") {
  const auto* team = TeamColors::lookup(league, id);
  uint32_t p = TeamColors::led(team ? team->primary : TeamColors::parse(primaryHex));
  uint32_t a = TeamColors::led(team ? team->secondary : TeamColors::parse(alternateHex));
  // Keep dark names readable. Use a neutral pair for completely unknown teams.
  if (p == LED_TEAM_BLACK) return {a == LED_TEAM_BLACK ? 0xD0D0D0u : a, LED_TEAM_BLACK};
  // The portal and simulator see only the high 5/6/5 bits of each channel.
  if (((p ^ a) & 0xF8FCF8) == 0) a = LED_TEAM_BLACK;
  return {p, a};
}
