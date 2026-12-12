#pragma once
#include <Arduino.h>

struct TouchEvt {
  enum Phase : uint8_t { NONE, DOWN, MOVE, UP } ph = NONE;
  int16_t x = 0, y = 0;       // current position (screen coords, 240x320)
  int16_t sx = 0, sy = 0;     // position at DOWN
  uint32_t t0 = 0;            // millis at DOWN
  bool moved = false;         // moved beyond tap slop since DOWN
  bool isTap() const { return ph == UP && !moved && millis() - t0 < 600; }
  int dx() const { return x - sx; }
  int dy() const { return y - sy; }
};

enum BootKey { BK_NONE = 0, BK_SHORT, BK_LONG };

namespace input {
void begin();
bool poll(TouchEvt& e);       // true when a new event is produced
BootKey bootKey();            // debounced BOOT button
uint32_t lastActivity();      // millis of last user touch/key
void poke();                  // mark activity
}
