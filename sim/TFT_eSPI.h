// Minimal software stand-in for TFT_eSPI: a 16bpp byte-swapped sprite and a "panel" buffer fed through pushPixels.
#pragma once
#include "Arduino.h"
#define TFT_BLACK 0x0000
#define PSRAM_ENABLE 1
extern uint16_t simDisplay[240 * 320];
struct TFT_eSPI {
  int ax = 0, ay = 0, aw = 0, ah = 0, cx = 0, cy = 0;
  void init() {} void invertDisplay(bool) {} void setRotation(int) {}
  void fillScreen(uint16_t) { memset(simDisplay, 0, sizeof simDisplay); }
  void startWrite() {} void endWrite() {}
  void setAddrWindow(int x, int y, int w, int h) { ax = x; ay = y; aw = w; ah = h; cx = 0; cy = 0; }
  void pushPixels(const void* d, uint32_t n) {
    const uint16_t* s = (const uint16_t*)d;
    for (uint32_t i = 0; i < n; i++) { int X = ax + cx, Y = ay + cy; if (X < 240 && Y < 320) simDisplay[Y * 240 + X] = s[i]; if (++cx >= aw) { cx = 0; cy++; } }
  }
  uint16_t getTouchRawZ() { return 0; } bool getTouchRaw(uint16_t*, uint16_t*) { return true; }
};
struct TFT_eSprite {
  uint16_t* buf = nullptr; int W = 0, H = 0;
  TFT_eSprite(TFT_eSPI*) {}
  void setColorDepth(int) {} void setAttribute(int, bool) {}
  void* createSprite(int w, int h) { W = w; H = h; buf = (uint16_t*)calloc(w * h, 2); return buf; }
  void* getPointer() { return buf; }
  void fillSprite(uint16_t c) { fillRect(0, 0, W, H, c); }
  void fillRect(int x, int y, int w, int h, uint16_t c) {
    uint16_t v = (c >> 8) | (c << 8);
    for (int j = max(0, y); j < min(H, y + h); j++) for (int i = max(0, x); i < min(W, x + w); i++) buf[j * W + i] = v;
  }
};
