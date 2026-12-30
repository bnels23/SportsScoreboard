#pragma once
#include "Config.h"

// Golf uses ESPN's leaderboard order. A playoff or Stableford tournament
// need not have the three lowest numerical scores at the top.
namespace Golf {
inline const char* tierName(GolfTier tier) {
  return tier == GolfTier::Major ? "major" : tier == GolfTier::Featured ? "featured" : "regular";
}

inline GolfTier classify(const char* title) {
  // Normalize punctuation, spacing and case, e.g. U.S. Open / US Open.
  char normalized[100];
  size_t n = 0;
  for (auto p = title; *p && n + 1 < sizeof(normalized); ++p) {
    unsigned char c = *p;
    if (isalnum(c)) normalized[n++] = toupper(c);
  }
  normalized[n] = 0;
  if (strEq(normalized, "THEMASTERS") || strEq(normalized, "MASTERS") ||
      strEq(normalized, "MASTERSTOURNAMENT") || strEq(normalized, "THEMASTERSTOURNAMENT") ||
      strEq(normalized, "PGACHAMPIONSHIP") || strEq(normalized, "THEPGACHAMPIONSHIP") ||
      strEq(normalized, "USOPEN") || strEq(normalized, "THEUSOPEN") ||
      strEq(normalized, "THEOPEN") || strEq(normalized, "THEOPENCHAMPIONSHIP") ||
      strEq(normalized, "BRITISHOPEN") || strEq(normalized, "OPENCHAMPIONSHIP"))
    return GolfTier::Major;
  // The Players, Signature Events (including prior sponsor names) and playoffs.
  static const char* const featured[] = {
    "PLAYERSCHAMPIONSHIP", "THESENTRY", "SENTRYTOURNAMENTOFCHAMPIONS",
    "PEBBLEBEACHPROAM", "GENESISINVITATIONAL", "ARNOLDPALMERINVITATIONAL",
    "RBCHERITAGE", "CADILLACCHAMPIONSHIP", "TRUISTCHAMPIONSHIP", "WELLSFARGOCHAMPIONSHIP",
    "MEMORIALTOURNAMENT", "TRAVELERSCHAMPIONSHIP", "FEDEXSTJUDE", "BMWCHAMPIONSHIP",
    "TOURCHAMPIONSHIP", "RYDERCUP", "PRESIDENTSCUP"
  };
  for (const char* match : featured) if (strstr(normalized, match)) return GolfTier::Featured;
  return GolfTier::Regular;
}

inline int priority(const GameInfo& g, bool boost = true) {
  const bool live = g.state == GS_LIVE || g.state == GS_BREAK;
  int base = live ? (g.state == GS_LIVE ? 1150 : 1080) : (g.state == GS_FINAL ? 110 : 80);
  if (!boost) return base;
  if (g.golf.tier == GolfTier::Major) return base + (live ? 525 : 240);
  if (g.golf.tier == GolfTier::Featured) return base + (live ? 450 : 180);
  return base;
}

inline void total(char (&out)[5], int score, bool matchPlay) {
  if (matchPlay) snprintf(out, sizeof(out), "%d%s", score / 2, score % 2 ? ".5" : "");
  else if (score == 0) copyStr(out, sizeof(out), "E");
  else snprintf(out, sizeof(out), "%+d", score);
}
inline void thru(char (&out)[4], uint8_t holes) {
  if (!holes || holes == 18) copyStr(out, sizeof(out), holes ? "F" : "-");
  else snprintf(out, sizeof(out), "%u", (unsigned)holes);
}
}  // namespace Golf
