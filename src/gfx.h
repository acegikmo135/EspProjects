#pragma once
#include <Arduino.h>
#include <vector>
#include <TFT_eSPI.h>
#include "config.h"

// RGB565 helper
constexpr uint16_t RGB(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }

namespace col {   // dark Material-style palette
constexpr uint16_t BG      = RGB(18, 20, 24);
constexpr uint16_t SURFACE = RGB(32, 35, 42);
constexpr uint16_t SURF2   = RGB(46, 50, 60);
constexpr uint16_t BAR     = RGB(10, 11, 14);
constexpr uint16_t TEXT    = RGB(236, 238, 242);
constexpr uint16_t TEXT2   = RGB(150, 156, 168);
constexpr uint16_t ACCENT  = RGB(66, 165, 245);
constexpr uint16_t ACCENT2 = RGB(38, 110, 180);
constexpr uint16_t GOOD    = RGB(102, 187, 106);
constexpr uint16_t WARN    = RGB(255, 183, 77);
constexpr uint16_t BAD     = RGB(239, 83, 80);
constexpr uint16_t WHITE   = 0xFFFF;
constexpr uint16_t BLACK   = 0x0000;
}

enum FontId { F_TINY = 0, F_SMALL, F_MED, F_BIG, F_HUGE };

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

void setFont(FontId f);
int  fontH(FontId f);
int  textW(const String& s, FontId f);
String fit(const String& s, int maxW, FontId f);   // ellipsize
// datum: 0=left 1=center 2=right, y is vertical middle of text
void text(int x, int y, const String& s, FontId f, uint16_t c, int align = 0);
void textBox(int x, int y, int w, int h, const String& s, FontId f, uint16_t c, int align = 1); // centred in box
// wrap into lines no wider than maxW (splits on \n and spaces)
void wrap(const String& s, int maxW, FontId f, std::vector<String>& out);

void rrect(int x, int y, int w, int h, int r, uint16_t c, uint16_t bg);          // AA filled round rect
void rrectO(int x, int y, int w, int h, int r, uint16_t c);                       // outline
void circle(int x, int y, int r, uint16_t c, uint16_t bg);                        // AA filled circle
uint16_t blend(uint16_t a, uint16_t b, uint8_t alpha);                            // alpha 0..255 of a over b

// Android-ish glyph icons (procedural). id from icons.h
void icon(int id, int cx, int cy, int size, uint16_t fg, uint16_t bg = col::BG);

// slide-transition helpers
void transitionSlide(const uint16_t* snap, bool push, int y0, int h, int steps);
void snapshot(uint16_t* dst);                     // copy framebuffer
uint16_t* allocSnap();

void setBacklight(uint8_t level);
}
