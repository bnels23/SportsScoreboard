#pragma once
#include "Config.h"
#include "Font5x7.h"
#if USE_HUB75
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#endif

class FrameBuffer {
 public:
  uint8_t px[MATRIX_H][MATRIX_W][3];
#if USE_HUB75
  MatrixPanel_I2S_DMA* panel = nullptr;
#endif

  void begin() {
    clear();
#if USE_HUB75
    HUB75_I2S_CFG cfg(MATRIX_W, MATRIX_H, 1);
    cfg.gpio.r1 = Pins::PIN_R1; cfg.gpio.g1 = Pins::PIN_G1; cfg.gpio.b1 = Pins::PIN_B1;
    cfg.gpio.r2 = Pins::PIN_R2; cfg.gpio.g2 = Pins::PIN_G2; cfg.gpio.b2 = Pins::PIN_B2;
    cfg.gpio.a = Pins::PIN_A; cfg.gpio.b = Pins::PIN_B; cfg.gpio.c = Pins::PIN_C; cfg.gpio.d = Pins::PIN_D;
    cfg.gpio.e = -1;
    cfg.gpio.lat = Pins::PIN_LAT; cfg.gpio.oe = Pins::PIN_OE; cfg.gpio.clk = Pins::PIN_CLK;
    // If your panel shows garbage/dim rows, try: cfg.driver = HUB75_I2S_CFG::FM6126A;
    panel = new MatrixPanel_I2S_DMA(cfg);
    panel->begin();
    panel->clearScreen();
#endif
  }

  void clear() { memset(px, 0, sizeof(px)); }

  void set(int x, int y, uint32_t c) {
    if (x < 0 || y < 0 || x >= MATRIX_W || y >= MATRIX_H) return;
    px[y][x][0] = (c >> 16) & 0xFF;
    px[y][x][1] = (c >> 8) & 0xFF;
    px[y][x][2] = c & 0xFF;
  }

  void hline(int x0, int x1, int y, uint32_t c) {
    for (int x = x0; x <= x1; x++) set(x, y, c);
  }

  void rect(int x, int y, int w, int h, uint32_t c) {
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++) set(x + i, y + j, c);
  }

  static int width5x7(const String& s) { return s.length() ? (int)s.length() * 6 - 1 : 0; }

  void text5x7(int x, int y, const String& s, uint32_t c) {
    for (size_t n = 0; n < s.length(); n++) {
      char ch = toupper(s[n]);
      if (ch < 0x20 || ch > 0x5A) ch = '?';
      const uint8_t* g = FONT5X7[ch - 0x20];
      for (int col = 0; col < 5; col++)
        for (int row = 0; row < 7; row++)
          if (g[col] & (1 << row)) set(x + col, y + row, c);
      x += 6;
    }
  }

  // Draws "N" (no # symbol) with the 3x5 font. Returns width consumed.
  int rank3x5(int x, int y, int rank, uint32_t c) {
    String s = String(rank);
    int start = x;
    for (size_t n = 0; n < s.length(); n++) {
      int idx = s[n] - '0';
      if (idx < 0 || idx > 9) continue;
      for (int col = 0; col < 3; col++)
        for (int row = 0; row < 5; row++)
          if (FONT3X5[idx][col] & (1 << row)) set(x + col, y + row, c);
      x += 4;
    }
    return x - start;
  }

  static int rank3x5Width(int rank) { return String(rank).length() * 4 - 1; }

  void toRgb565(uint8_t* out) const {  // big-endian RGB565, 4096 bytes
    int i = 0;
    for (int y = 0; y < MATRIX_H; y++)
      for (int x = 0; x < MATRIX_W; x++) {
        uint16_t v = ((px[y][x][0] & 0xF8) << 8) | ((px[y][x][1] & 0xFC) << 3) | (px[y][x][2] >> 3);
        out[i++] = v >> 8;
        out[i++] = v & 0xFF;
      }
  }

  void flush(int brightness) {
#if USE_HUB75
    panel->setBrightness8(brightness);
    for (int y = 0; y < MATRIX_H; y++)
      for (int x = 0; x < MATRIX_W; x++) panel->drawPixelRGB888(x, y, px[y][x][0], px[y][x][1], px[y][x][2]);
#endif
#if ENABLE_SERIAL_STREAM
    static uint32_t lastStream = 0;
    if (millis() - lastStream >= 100) {  // ~10 FPS
      lastStream = millis();
      static uint8_t pkt[4 + MATRIX_W * MATRIX_H * 2];
      pkt[0] = 0xAA; pkt[1] = 0x55; pkt[2] = MATRIX_W; pkt[3] = MATRIX_H;
      toRgb565(pkt + 4);
      xSemaphoreTake(serialLock(), portMAX_DELAY);
      Serial.write(pkt, sizeof(pkt));
      xSemaphoreGive(serialLock());
    }
#endif
  }
};

// Curated LED-tuned colors for favorites, Big 12, Big Ten, MVC, WNBA, and major opponents
// (used for favorites AND whenever ESPN nextEvent omits team.color).
inline uint32_t lookupKnownTeamColor(const String& abbr, LeagueId league) {
  if (abbr == "UNI" && league != L_NFL) return 0xAA44FF;   // UNI Panther Purple
  if (abbr == "IOWA" && league != L_NFL) return 0xFFD000;  // Iowa Hawkeye Gold
  if (abbr == "ISU" && league != L_NFL) return 0xFF2233;   // Iowa State Cardinal
  if (abbr == "IND" && league == L_WNBA) return 0xFF2A3C;  // Indiana Fever Red

  struct Entry { const char* abbr; uint32_t col; };
  static const Entry kCollege[] = {
      // Big 12
      {"KU", 0x2288FF},   {"KSU", 0xAA55FF},  {"BYU", 0x2277FF},  {"BU", 0x22CC55},
      {"HOU", 0xFF2233},  {"TTU", 0xFF2828},  {"TCU", 0x9944FF},  {"CIN", 0xFF2233},
      {"WVU", 0xFFCC00},  {"OKST", 0xFF6600}, {"UTAH", 0xFF2222}, {"ARIZ", 0xFF2244},
      {"ASU", 0xFFBB22},  {"COLO", 0xE5C158}, {"UCF", 0xE5C158},
      // Big Ten
      {"PUR", 0xE5B84B},  {"NEB", 0xFF2233},  {"IU", 0xEE2233},   {"ILL", 0xFF5511},
      {"MINN", 0xFFCC22}, {"WIS", 0xFF2222},  {"MSU", 0x22DD66},  {"MICH", 0xFFCC00},
      {"OSU", 0xFF2233},  {"PSU", 0x3388FF},  {"ORE", 0x22DD55},  {"WASH", 0x9955FF},
      {"USC", 0xFF2233},  {"UCLA", 0x33AAFF}, {"MD", 0xFF2233},   {"RUTG", 0xFF2233},
      {"NW", 0x9955FF},
      // MVC / Regional / FCS
      {"DRKE", 0x3388FF}, {"BRAD", 0xFF2233}, {"SIU", 0xCC3355},  {"BEL", 0x3377FF},
      {"INST", 0x3388FF}, {"ILST", 0xFF2233}, {"MOST", 0xCC3355}, {"EVAN", 0x9944FF},
      {"VAL", 0xFFBB22},  {"UIC", 0xFF3344},  {"MUR", 0xFFCC00},  {"LUC", 0xFFBB22},
      {"NDSU", 0x22CC44}, {"SDSU", 0x3388FF}, {"USD", 0xFF2233},  {"UND", 0x22CC55},
      {"CREI", 0x3388FF}, {"OMA", 0xFF3333},  {"WTBG", 0xFF7722},
      // Major national powers
      {"ALA", 0xFF2244},  {"UGA", 0xFF2233},  {"TEX", 0xFF6611},  {"UK", 0x2277FF},
      {"UNC", 0x55BBFF},  {"DUKE", 0x2266FF}, {"CONN", 0x3388FF}, {"UVA", 0xFF6622},
      {"LOU", 0xFF2233},  {"MIA", 0xFF6622},  {"ND", 0xE5B84B},   {"TENN", 0xFF7700},
      {"AUB", 0xFF6611},  {"FLA", 0x2277FF},  {"LSU", 0xAA55FF},  {"GONZ", 0x3388FF},
      {"MARQ", 0xFFCC00}, {"VILL", 0x3399FF}, {"SC", 0xFF2244},   {"MISS", 0x3388FF},
      {"VT", 0xFF6622},   {"UNLV", 0xFF2233},
  };
  static const Entry kWnba[] = {
      {"NYL", 0x44EEBB}, {"LVA", 0xFF2233}, {"MIN", 0x33AAFF}, {"CON", 0xFF6622},
      {"SEA", 0x22DD66}, {"PHX", 0xAA55FF}, {"DAL", 0x66EE22}, {"CHI", 0x44BBFF},
      {"ATL", 0xFF2244}, {"LA", 0xAA55FF},  {"WAS", 0xFF2244}, {"GSV", 0xAA66FF},
  };
  if (league == L_WNBA) {
    for (const auto& e : kWnba)
      if (abbr == e.abbr) return e.col;
  } else if (league == L_CFB || league == L_CBB || league == L_WCBB) {
    for (const auto& e : kCollege)
      if (abbr == e.abbr) return e.col;
  }
  return 0;
}

// Make team colors accurate and vivid on a black RGB LED matrix (never turning crimson/blue/green into white).
inline uint32_t boostLedColor(const String& primaryHex, const String& altHex, const String& abbr, LeagueId league) {
  // Always use vibrant tuned colors for our core favorites.
  if (abbr == "UNI" && league != L_NFL) return 0xAA44FF;
  if (abbr == "IOWA" && league != L_NFL) return 0xFFD000;
  if (abbr == "ISU" && league != L_NFL) return 0xFF2233;
  if (abbr == "IND" && league == L_WNBA) return 0xFF2A3C;

  auto parse = [](const String& h, uint32_t& out) {
    if (h.length() != 6) return false;
    out = strtoul(h.c_str(), nullptr, 16);
    return true;
  };
  auto lum = [](uint32_t c) { return 0.299f * ((c >> 16) & 255) + 0.587f * ((c >> 8) & 255) + 0.114f * (c & 255); };
  auto chroma = [](uint32_t c) {
    int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    return max(r, max(g, b)) - min(r, min(g, b));
  };
  auto sat = [](uint32_t c) {
    int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    int mx = max(r, max(g, b)), mn = min(r, min(g, b));
    return mx > 0 ? (float)(mx - mn) / (float)mx : 0.0f;
  };

  uint32_t c = 0;
  if (!parse(primaryHex, c)) {
    uint32_t known = lookupKnownTeamColor(abbr, league);
    if (known) return known;
    uint32_t h = 0;
    for (size_t i = 0; i < abbr.length(); i++) h = h * 31 + abbr[i];
    static const uint32_t pal[8] = {0x33CCFF, 0xFF8833, 0x44EE66, 0xFF5577, 0xFFCC33, 0x55EECC, 0xAA66FF, 0xFF6644};
    return pal[h % 8];
  }

  // Only fall back to alternateColor if primary is near-black/achromatic OR very dark navy/charcoal,
  // AND alternateColor is genuinely colorful (NOT white or gray!).
  bool primaryDarkNeutral = (max((int)((c >> 16) & 255), max((int)((c >> 8) & 255), (int)(c & 255))) < 48) ||
                            (chroma(c) < 22 && lum(c) < 110);
  bool primaryVeryDark = lum(c) < 46;
  uint32_t a = 0;
  if ((primaryDarkNeutral || primaryVeryDark) && parse(altHex, a)) {
    if (sat(a) >= 0.40f && chroma(a) >= 60 && lum(a) >= 75) {
      c = a;
    }
  }

  // If still near-black with no colorful alternate, try known table before brightening.
  int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
  int mx = max(r, max(g, b));
  int mn = min(r, min(g, b));
  if (mx < 24) {
    uint32_t known = lookupKnownTeamColor(abbr, league);
    return known ? known : 0xD0D0D0;
  }

  // Preserve hue while boosting brightness and keeping saturation punchy for LEDs.
  if (mx < 215 || lum(c) < 95) {
    // Slightly pull down the floor on dark murky colors (e.g. dark forest green MSU #173f35) so hue stays rich.
    if (mx < 110 && (mx - mn) >= 18) {
      int cut = (int)(mn * 0.45f);
      r = max(0, r - cut); g = max(0, g - cut); b = max(0, b - cut);
      mx = max(r, max(g, b));
    }
    if (mx > 0) {
      float k = 245.0f / (float)mx;
      r = min(255, (int)(r * k));
      g = min(255, (int)(g * k));
      b = min(255, (int)(b * k));
    }
    // Deep pure blues/purples look dim on LEDs because human eyes are less sensitive to blue — lift slightly.
    float boostedLum = 0.299f * r + 0.587f * g + 0.114f * b;
    if (boostedLum < 85 && b >= r && b >= g) {
      r = min(255, r + 35);
      g = min(255, g + 65);
    } else if (boostedLum < 80 && r > g && r > b) {
      g = min(255, g + 25);
      b = min(255, b + 20);
    }
  }
  return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}
