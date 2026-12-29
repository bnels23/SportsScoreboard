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
