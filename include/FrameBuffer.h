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

  // Draws "#N" with the 3x5 font. Returns width consumed.
  int rank3x5(int x, int y, int rank, uint32_t c) {
    String s = "#" + String(rank);
    int start = x;
    for (size_t n = 0; n < s.length(); n++) {
      int idx = s[n] == '#' ? 10 : s[n] - '0';
      if (idx < 0 || idx > 10) idx = 10;
      for (int col = 0; col < 3; col++)
        for (int row = 0; row < 5; row++)
          if (FONT3X5[idx][col] & (1 << row)) set(x + col, y + row, c);
      x += 4;
    }
    return x - start;
  }

  static int rank3x5Width(int rank) { return (1 + String(rank).length()) * 4 - 1; }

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

// Make dark team colors visible on an LED matrix.
inline uint32_t boostLedColor(const String& primaryHex, const String& altHex, const String& abbr, LeagueId league) {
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
  uint32_t c;
  if (!parse(primaryHex, c)) {
    // Pleasant deterministic color from the abbreviation.
    uint32_t h = 0;
    for (size_t i = 0; i < abbr.length(); i++) h = h * 31 + abbr[i];
    static const uint32_t pal[8] = {0x33CCFF, 0xFF8833, 0x66FF66, 0xFF66CC, 0xFFEE55, 0x55FFCC, 0xCC99FF, 0xFF7755};
    return pal[h % 8];
  }
  if (lum(c) < 72) {
    uint32_t a;
    if (parse(altHex, a) && lum(a) >= 72) c = a;
  }
  int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
  int mx = max(r, max(g, b));
  if (lum(c) < 72 || mx < 180) {
    if (mx < 8) return 0xC8C8C8;
    float k = 230.0f / mx;
    r = min(255, (int)(r * k)); g = min(255, (int)(g * k)); b = min(255, (int)(b * k));
  }
  return ((uint32_t)r << 16) | (g << 8) | b;
}
