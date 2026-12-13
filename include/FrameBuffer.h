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

  bool begin() {
    clear();
#if USE_HUB75
    HUB75_I2S_CFG cfg(MATRIX_W, MATRIX_H, 1);
    cfg.gpio.r1 = Pins::PIN_R1; cfg.gpio.g1 = Pins::PIN_G1; cfg.gpio.b1 = Pins::PIN_B1;
    cfg.gpio.r2 = Pins::PIN_R2; cfg.gpio.g2 = Pins::PIN_G2; cfg.gpio.b2 = Pins::PIN_B2;
    cfg.gpio.a = Pins::PIN_A; cfg.gpio.b = Pins::PIN_B; cfg.gpio.c = Pins::PIN_C; cfg.gpio.d = Pins::PIN_D;
    cfg.gpio.e = -1;
    cfg.gpio.lat = Pins::PIN_LAT; cfg.gpio.oe = Pins::PIN_OE; cfg.gpio.clk = Pins::PIN_CLK;
    // Waveshare RGB-Matrix-P4-64x32 uses FM6124 driver chips (FM6126A is another option if rows look dim/garbled).
    cfg.driver = HUB75_I2S_CFG::FM6124;
    cfg.i2sspeed = HUB75_I2S_CFG::HZ_8M;
    cfg.latch_blanking = 4;
    panel = new MatrixPanel_I2S_DMA(cfg);
    if (!panel->begin()) {
      logf("HUB75 panel begin() failed (out of DMA RAM?)");
      delete panel;
      panel = nullptr;
      return false;
    } else {
      panel->clearScreen();
    }
#endif
    return true;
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

  static void glyph5x7Bounds(char rawCh, int& firstCol, int& lastCol) {
    char ch = toupper((unsigned char)rawCh);
    if (ch < 0x20 || ch > 0x5A) ch = '?';
    const uint8_t* g = FONT5X7[ch - 0x20];
    firstCol = 5;
    lastCol = -1;
    for (int col = 0; col < 5; col++) {
      if (g[col]) {
        if (firstCol == 5) firstCol = col;
        lastCol = col;
      }
    }
  }

  // Proportionally kerned 5x7 text (trims blank side columns on I, 1, :, ., ! for crisp spacing).
  static int width5x7Prop(const String& s, int spaceW = 3) {
    if (!s.length()) return 0;
    int w = 0;
    for (size_t n = 0; n < s.length(); n++) {
      if (s[n] == ' ') {
        w += spaceW;
      } else {
        int f, l;
        glyph5x7Bounds(s[n], f, l);
        w += (l >= f) ? (l - f + 1) : 2;
      }
      if (n + 1 < s.length() && s[n] != ' ' && s[n + 1] != ' ') w += 1;
    }
    return w;
  }

  int text5x7Prop(int x, int y, const String& s, uint32_t c, int spaceW = 3) {
    int start = x;
    for (size_t n = 0; n < s.length(); n++) {
      if (s[n] == ' ') {
        x += spaceW;
        continue;
      }
      char ch = toupper((unsigned char)s[n]);
      if (ch < 0x20 || ch > 0x5A) ch = '?';
      const uint8_t* g = FONT5X7[ch - 0x20];
      int f, l;
      glyph5x7Bounds(ch, f, l);
      if (l >= f) {
        for (int col = f; col <= l; col++)
          for (int row = 0; row < 7; row++)
            if (g[col] & (1 << row)) set(x + (col - f), y + row, c);
        x += (l - f + 1);
      } else {
        x += 2;
      }
      if (n + 1 < s.length() && s[n + 1] != ' ') x += 1;
    }
    return x - start;
  }

  // Crisp 3x5 micro-font text (with crisp 4px N and 5px M/W uppercase glyphs for NFL, MBB, WBB, WNBA, ESPN).
  static int glyph3x5Cols(char rawCh, uint8_t out[5]) {
    char ch = toupper((unsigned char)rawCh);
    if (ch == 'N') { out[0] = 0x1F; out[1] = 0x02; out[2] = 0x04; out[3] = 0x1F; return 4; }
    if (ch == 'M') { out[0] = 0x1F; out[1] = 0x02; out[2] = 0x04; out[3] = 0x02; out[4] = 0x1F; return 5; }
    if (ch == 'W') { out[0] = 0x1F; out[1] = 0x08; out[2] = 0x04; out[3] = 0x08; out[4] = 0x1F; return 5; }
    int idx = font3x5Index(ch);
    if (idx < 0) return 0;
    int f = 3, l = -1;
    for (int col = 0; col < 3; col++) {
      if (FONT3X5[idx][col]) {
        if (f == 3) f = col;
        l = col;
      }
    }
    if (l < f) return 0;
    int n = 0;
    for (int col = f; col <= l; col++) out[n++] = FONT3X5[idx][col];
    return n;
  }

  static int width3x5(const String& s) {
    if (!s.length()) return 0;
    int w = 0;
    uint8_t cols[5];
    for (size_t n = 0; n < s.length(); n++) {
      if (s[n] == ' ') {
        w += 2;
      } else {
        int cw = glyph3x5Cols(s[n], cols);
        if (!cw) continue;
        w += cw;
      }
      if (n + 1 < s.length() && s[n] != ' ' && s[n + 1] != ' ') w += 1;
    }
    return w;
  }

  int text3x5(int x, int y, const String& s, uint32_t c) {
    int start = x;
    uint8_t cols[5];
    for (size_t n = 0; n < s.length(); n++) {
      if (s[n] == ' ') {
        x += 2;
        continue;
      }
      int cw = glyph3x5Cols(s[n], cols);
      if (!cw) continue;
      for (int col = 0; col < cw; col++)
        for (int row = 0; row < 5; row++)
          if (cols[col] & (1 << row)) set(x + col, y + row, c);
      x += cw;
      if (n + 1 < s.length() && s[n + 1] != ' ') x += 1;
    }
    return x - start;
  }

  // Draws "N" (no # symbol) with the 3x5 font. Returns width consumed.
  int rank3x5(int x, int y, int rank, uint32_t c) {
    return text3x5(x, y, String(rank), c);
  }

  static int rank3x5Width(int rank) { return width3x5(String(rank)); }

  // Scale the entire framebuffer by k in [0..1] (for smooth transitions).
  void scaleAll(float k) {
    if (k >= 0.999f) return;
    if (k <= 0.001f) { clear(); return; }
    for (int y = 0; y < MATRIX_H; y++)
      for (int x = 0; x < MATRIX_W; x++) {
        px[y][x][0] = (uint8_t)(px[y][x][0] * k);
        px[y][x][1] = (uint8_t)(px[y][x][1] * k);
        px[y][x][2] = (uint8_t)(px[y][x][2] * k);
      }
  }

  void toRgb565(uint8_t* out, int firstRow = 0, int rows = MATRIX_H) const {  // big-endian RGB565, 4096 bytes
    int i = 0;
    for (int y = firstRow; y < firstRow + rows; y++)
      for (int x = 0; x < MATRIX_W; x++) {
        uint16_t v = ((px[y][x][0] & 0xF8) << 8) | ((px[y][x][1] & 0xFC) << 3) | (px[y][x][2] >> 3);
        out[i++] = v >> 8;
        out[i++] = v & 0xFF;
      }
  }

  void flush(int brightness) {
    brightness = constrain(brightness, MIN_BRIGHTNESS, MAX_BRIGHTNESS);
#if USE_HUB75
    if (panel) {
      panel->setBrightness8(brightness);
      for (int y = 0; y < MATRIX_H; y++)
        for (int x = 0; x < MATRIX_W; x++) panel->drawPixelRGB888(x, y, px[y][x][0], px[y][x][1], px[y][x][2]);
    }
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

// Primary-first, hue-preserving LED color calibration in HSV space.
// Preserves team primary colors across all leagues (only falling back to alternateColor when primary is
// near-black or dark neutral charcoal/gray) while compensating for HUB75 RGB LED perceptual quirks.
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
  auto lumRgb = [](int r, int g, int b) { return 0.299f * r + 0.587f * g + 0.114f * b; };
  auto rgbToHsv = [](int r, int g, int b, float& hDeg, float& s, float& v) {
    float rf = r / 255.0f, gf = g / 255.0f, bf = b / 255.0f;
    float mx = max(rf, max(gf, bf)), mn = min(rf, min(gf, bf));
    float d = mx - mn;
    v = mx;
    s = (mx > 0.0001f) ? (d / mx) : 0.0f;
    if (d < 0.0001f) {
      hDeg = 0.0f;
    } else if (mx == rf) {
      hDeg = 60.0f * fmodf((gf - bf) / d + 6.0f, 6.0f);
    } else if (mx == gf) {
      hDeg = 60.0f * ((bf - rf) / d + 2.0f);
    } else {
      hDeg = 60.0f * ((rf - gf) / d + 4.0f);
    }
  };
  auto hsvToRgb = [](float hDeg, float s, float v) -> uint32_t {
    s = max(0.0f, min(1.0f, s));
    v = max(0.0f, min(1.0f, v));
    float h = fmodf(hDeg, 360.0f);
    if (h < 0.0f) h += 360.0f;
    float c = v * s;
    float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    float m = v - c;
    float rf = 0, gf = 0, bf = 0;
    if (h < 60.0f)       { rf = c; gf = x; bf = 0; }
    else if (h < 120.0f) { rf = x; gf = c; bf = 0; }
    else if (h < 180.0f) { rf = 0; gf = c; bf = x; }
    else if (h < 240.0f) { rf = 0; gf = x; bf = c; }
    else if (h < 300.0f) { rf = x; gf = 0; bf = c; }
    else                 { rf = c; gf = 0; bf = x; }
    int r = min(255, max(0, (int)lroundf((rf + m) * 255.0f)));
    int g = min(255, max(0, (int)lroundf((gf + m) * 255.0f)));
    int b = min(255, max(0, (int)lroundf((bf + m) * 255.0f)));
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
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

  int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
  int mx = max(r, max(g, b)), mn = min(r, min(g, b));
  int chroma = mx - mn;

  // Strictly primary-first: only swap to alternateColor when primary is near-black (mx < 36)
  // or dark neutral charcoal/gray (chroma < 18 and mx < 110).
  bool isBlackOrDarkGray = (mx < 36) || (chroma < 18 && mx < 110);
  uint32_t a = 0;
  if (isBlackOrDarkGray && parse(altHex, a)) {
    int ar = (a >> 16) & 255, ag = (a >> 8) & 255, ab = a & 255;
    int amx = max(ar, max(ag, ab)), amn = min(ar, min(ag, ab));
    int ach = amx - amn;
    float asat = amx > 0 ? (float)ach / (float)amx : 0.0f;
    if ((asat >= 0.35f && ach >= 50 && lumRgb(ar, ag, ab) >= 55.0f) || (mx < 24 && amx >= 150)) {
      r = ar; g = ag; b = ab;
      mx = amx; mn = amn; chroma = ach;
    }
  }

  if (mx < 24) {
    uint32_t known = lookupKnownTeamColor(abbr, league);
    return known ? known : 0xD0D0D0;
  }

  float h, s, v;
  rgbToHsv(r, g, b, h, s, v);

  // Neutral / silver / white primaries (e.g. Raiders, Spurs, Nets)
  if (s < 0.15f) {
    float nv = max(0.78f, min(0.95f, v));
    return hsvToRgb(h, s, nv);
  }

  float nh = h, ns = s, nv = v;
  // Slightly enrich saturation on dark primaries so lifting value never washes them into pastels.
  if (v < 0.45f && s >= 0.35f) ns = min(1.0f, s * 1.15f + 0.08f);

  if (h >= 330.0f || h < 18.0f) {
    // Red / Crimson / Garnet / Maroon: keep dark garnet/maroon (FSU, MINN, WSH) rich red, never hot pink.
    if (h >= 330.0f && h < 350.0f && v < 0.55f) {
      nh = min(358.0f, h + 10.0f);
      ns = min(1.0f, max(ns, 0.88f));
      nv = max(v, 0.84f);
    } else {
      if (s >= 0.50f) ns = min(1.0f, max(ns, 0.85f));
      nv = max(v, 0.92f);
    }
  } else if (h < 65.0f) {
    // Brown / Orange / Gold / Yellow
    nv = max(v, 0.90f);
    if (v < 0.35f) {  // Dark brown (CLE) -> rich burnt orange-brown
      nv = 0.85f;
      ns = min(1.0f, max(ns, 0.90f));
    }
  } else if (h < 162.0f) {
    // Forest / Kelly / Lime Green: cap brightness slightly and trim blue undertone so GB/NYJ stay true green.
    if (h >= 135.0f && v < 0.45f) {
      nh = max(128.0f, h - 14.0f);
      ns = min(1.0f, max(ns, 0.85f));
      nv = max(v, 0.80f);
    } else {
      nv = max(v, 0.85f);
    }
  } else if (h < 196.0f) {
    // Teal / Midnight Green / Aqua: keep green-dominant (G >= B) so JAX/PHI/MIA read teal/green, not sky blue!
    if (h < 172.0f && v < 0.35f) {         // Deep forest-teal (MSU) -> Spartan green
      nh = 142.0f; ns = 0.86f; nv = 0.78f;
    } else if (h >= 182.0f && v < 0.38f) { // Midnight green (PHI) -> deep green-teal
      nh = 166.0f; ns = 0.92f; nv = 0.78f;
    } else {                               // Classic teal (JAX, MIA) -> true teal
      nh = min(h, 176.0f);
      if (v < 0.65f) ns = min(1.0f, max(ns, 0.92f));
      nv = max(v, 0.84f);
    }
  } else if (h < 252.0f) {
    // Sky / Royal / Navy Blue: lift value cleanly while preserving true royal blue hue (never cyan/sky).
    if (h >= 205.0f && v < 0.65f) {
      nh = max(210.0f, min(226.0f, h));
      ns = (v < 0.45f) ? min(ns, 0.84f) : min(ns, 0.90f);
      nv = 0.96f;
    } else {
      nv = max(v, 0.92f);
    }
  } else {
    // Purple / Violet (BAL, MIN, LSU, TCU, KSU): keep vivid purple, never lavender.
    if (h < 275.0f) nh = max(264.0f, min(286.0f, h));
    ns = (v < 0.45f) ? min(ns, 0.80f) : min(ns, 0.88f);
    nv = max(v, 0.95f);
  }
  return hsvToRgb(nh, ns, nv);
}
