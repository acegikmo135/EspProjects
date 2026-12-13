#pragma once
#include <Arduino.h>
#include <vector>
#include <TFT_eSPI.h>
#include "config.h"

// RGB565 helper
constexpr uint16_t RGB(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }

// iOS-style semantic palette. Values are switched at run time by gfx::setTheme().
namespace col {
extern uint16_t BG;        // page background (grouped background)
extern uint16_t SURFACE;   // cells / cards
extern uint16_t SURF2;     // raised fills, pressed cells, tracks
extern uint16_t BAR;       // status / nav bar
extern uint16_t SEP;       // hairlines
extern uint16_t TEXT;
extern uint16_t TEXT2;     // secondary text
extern uint16_t ACCENT;
extern uint16_t ACCENT2;   // darker accent (pressed)
extern uint16_t GOOD;
extern uint16_t WARN;
extern uint16_t BAD;
constexpr uint16_t WHITE = 0xFFFF;
constexpr uint16_t BLACK = 0x0000;
}

enum FontId { F_TINY = 0, F_SMALL, F_MED, F_BIG, F_HUGE, F_SEMI, F_CLOCK };

namespace gfx {
extern TFT_eSPI tft;
extern TFT_eSprite fb;      // 240x320 framebuffer in PSRAM
extern uint16_t* px;        // raw framebuffer pointer (byte-swapped RGB565, ready to push)

bool begin();
void flush();                                   // push dirty region to the panel
void flushRect(int x, int y, int w, int h);
void dirty(int x, int y, int w, int h);
void dirtyAll();
bool isDirty();
void markClean();
void dim(int y, int h);                         // darken a band (for modal dialogs)

// ---- theme
void setTheme(bool dark);
bool isDark();
extern uint8_t wallpaper;                       // 0..3
const int WALLPAPERS = 4;
const char* wallpaperName(int i);
void drawWallpaper(int y, int h);               // vertical gradient background (home / lock)

// ---- colour helpers
uint16_t blend(uint16_t a, uint16_t b, uint8_t alpha);   // alpha 0..255 of a over b
uint16_t mix(uint16_t a, uint16_t b, float t);           // 0 -> a, 1 -> b
uint16_t lighten(uint16_t c, float amt);
uint16_t darken(uint16_t c, float amt);

// ---- text (anti-aliased Inter bitmap fonts)
int  fontH(FontId f);
int  textW(const String& s, FontId f);
String fit(const String& s, int maxW, FontId f);   // ellipsize
// align: 0=left 1=center 2=right, y is the vertical middle of the capital letters
void text(int x, int y, const String& s, FontId f, uint16_t c, int align = 0);
void textBox(int x, int y, int w, int h, const String& s, FontId f, uint16_t c, int align = 1); // centred in box
void wrap(const String& s, int maxW, FontId f, std::vector<String>& out);   // splits on \n and spaces

// ---- primitives, all anti-aliased and alpha-capable (alpha 0..255)
void clip(int y0, int y1);                      // restrict drawing to rows y0..y1 (inclusive)
void unclip();
void fill(int x, int y, int w, int h, uint16_t c, uint8_t a = 255);
void gradV(int x, int y, int w, int h, uint16_t top, uint16_t bot);
void squircle(int x, int y, int w, int h, int r, uint16_t c, uint8_t a = 255);
void squircleG(int x, int y, int w, int h, int r, uint16_t top, uint16_t bot, uint8_t a = 255);
void squircleRing(int x, int y, int w, int h, int r, int t, uint16_t c, uint8_t a = 255);
void shadow(int x, int y, int w, int h, int r, int spread = 8, uint8_t strength = 90);
void disc(int cx, int cy, float r, uint16_t c, uint8_t a = 255);
void ring(int cx, int cy, float ro, float ri, uint16_t c, uint8_t a = 255);
void arc(int cx, int cy, float ro, float ri, float deg0, float deg1, uint16_t c, uint8_t a = 255);   // degrees, 0 = east, clockwise
void line(float x0, float y0, float x1, float y1, float w, uint16_t c, uint8_t a = 255);              // round caps
void maskBlit(const uint8_t* m, int mw, int mh, int x, int y, int w, int h, uint16_t c, uint8_t a = 255);   // area-resampled alpha mask
void tri(float x0, float y0, float x1, float y1, float x2, float y2, uint16_t c, uint8_t a = 255);
// legacy names (bg argument is ignored: everything blends with what is already on screen)
inline void rrect(int x, int y, int w, int h, int r, uint16_t c, uint16_t = 0) { squircle(x, y, w, h, r, c); }
inline void rrectO(int x, int y, int w, int h, int r, uint16_t c) { squircleRing(x, y, w, h, r, 1, c); }
inline void circle(int x, int y, int r, uint16_t c, uint16_t = 0) { disc(x, y, r, c); }

// ---- glyph icons (procedural, SF-symbol-ish). id from icons.h
void icon(int id, int cx, int cy, int size, uint16_t fg, uint16_t bg = 0);

// ---- slide-transition helpers
void transitionSlide(const uint16_t* snap, bool push, int y0, int h, int steps);
void snapshot(uint16_t* dst);                     // copy framebuffer
uint16_t* allocSnap();

void setBacklight(uint8_t level);
}
