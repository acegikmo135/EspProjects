#include "input.h"
#include "gfx.h"
#include "config.h"

namespace input {
static uint32_t lastPoll = 0, lastAct = 0;
static bool down = false, pending = false;
static uint8_t miss = 0;
static float fx = 0, fy = 0;
static TouchEvt cur;

void begin() {
  pinMode(PIN_BOOT, INPUT_PULLUP);
  lastAct = millis();
}
uint32_t lastActivity() { return lastAct; }
void poke() { lastAct = millis(); }

static void readXY(int& x, int& y) {
  uint16_t rx = 0, ry = 0;
  gfx::tft.getTouchRaw(&rx, &ry);          // always returns true -> we gate on Z before calling this
  x = map((long)rx, TOUCH_RAW_HI, TOUCH_RAW_LO, 0, SCR_W);   // X mirrored only
  y = map((long)ry, TOUCH_RAW_LO, TOUCH_RAW_HI, 0, SCR_H);
  x = constrain(x, 0, SCR_W - 1);
  y = constrain(y, 0, SCR_H - 1);
}

bool poll(TouchEvt& e) {
  uint32_t now = millis();
  if (now - lastPoll < 8) return false;
  lastPoll = now;

  uint16_t z = gfx::tft.getTouchRawZ();
  if (z > TOUCH_Z_MIN) {
    miss = 0;
    int x, y; readXY(x, y);
    if (!down) {
      if (!pending) { pending = true; return false; }   // debounce: need two consecutive pressed reads
      pending = false; down = true; lastAct = now;
      fx = x; fy = y;
      cur = TouchEvt(); cur.ph = TouchEvt::DOWN; cur.x = x; cur.y = y; cur.sx = x; cur.sy = y; cur.t0 = now;
      e = cur; return true;
    }
    fx += (x - fx) * 0.55f; fy += (y - fy) * 0.55f;      // light smoothing
    int nx = (int)(fx + 0.5f), ny = (int)(fy + 0.5f);
    if (nx == cur.x && ny == cur.y) return false;
    cur.x = nx; cur.y = ny; lastAct = now;
    if (abs(cur.x - cur.sx) > 8 || abs(cur.y - cur.sy) > 8) cur.moved = true;
    cur.ph = TouchEvt::MOVE; e = cur; return true;
  }
  pending = false;
  if (down) {
    if (++miss >= 3) {
      down = false; miss = 0; cur.ph = TouchEvt::UP; e = cur; return true;
    }
  }
  return false;
}

BootKey bootKey() {
  static bool was = false; static uint32_t t0 = 0; static bool longSent = false;
  bool p = digitalRead(PIN_BOOT) == LOW;
  uint32_t now = millis();
  if (p && !was) { was = true; t0 = now; longSent = false; }
  else if (p && was && !longSent && now - t0 > 700) { longSent = true; lastAct = now; return BK_LONG; }
  else if (!p && was) {
    was = false;
    if (!longSent && now - t0 > 40) { lastAct = now; return BK_SHORT; }
  }
  return BK_NONE;
}
}  // namespace input
