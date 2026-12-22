// 8-LED WS2812B status strip: pure frame logic (no hardware), unit-tested on the host.
// Left 4 LEDs = hub receiver, right 4 LEDs = RX receiver. Each side is a bar that grows from the OUTER edge towards the middle.
#pragma once
#include <stdint.h>
#include <math.h>
namespace sl {

struct Ctx  { uint32_t now; bool presMode, present, calib, learn, rec, baseValid; float thr; };
struct Side { bool isHub, nodeOk, linkOk, warm; float z; float rssi; };

static inline void fill(uint8_t c[4][3], uint8_t r, uint8_t g, uint8_t b) { for (int p = 0; p < 4; p++) { c[p][0] = r; c[p][1] = g; c[p][2] = b; } }
static inline void one(uint8_t c[4][3], int p, uint8_t r, uint8_t g, uint8_t b) { c[p][0] = r; c[p][1] = g; c[p][2] = b; }

// level 0..4 for presence strength: how close the strongest link of this receiver is to the detection threshold
static inline int presLevel(float z, float thr) {
  float f = z / (thr > 0.5f ? thr : 0.5f);
  return f >= 1.0f ? 4 : f >= 0.8f ? 3 : f >= 0.55f ? 2 : f >= 0.3f ? 1 : 0;
}
// level 0..4 for radio strength (RSSI, dBm)
static inline int rssiLevel(float r) { return r > -55 ? 4 : r > -65 ? 3 : r > -75 ? 2 : r > -85 ? 1 : 0; }

// c[p] = colour of the LED p (p = 0 outer edge ... 3 next to the middle), before brightness scaling
static inline void side(const Ctx& x, const Side& s, uint8_t c[4][3]) {
  fill(c, 0, 0, 0);
  if (!s.nodeOk) {                                           // hub radio failed / RX not heard
    if (s.isHub) { if ((x.now / 60) & 1) fill(c, 255, 0, 0); } else if ((x.now / 250) & 1) fill(c, 255, 0, 255);
    return;
  }
  if (!s.linkOk) { if ((x.now / 500) & 1) fill(c, 255, 0, 0); return; }          // no transmitter heard
  if (x.presMode) {
    if (x.calib)  { if ((x.now / 125) & 1) fill(c, 255, 190, 0); return; }
    if (x.learn)  { if ((x.now / 200) & 1) fill(c, 0, 200, 255); return; }
    if (x.rec)    { if ((x.now / 250) & 1) fill(c, 170, 0, 255); return; }
    if (!x.baseValid) { if ((x.now / 500) & 1) fill(c, 255, 120, 0); return; }   // press Calibrate
    if (!s.warm)  { if ((x.now / 500) & 1) fill(c, 0, 60, 255); return; }         // warming up
    int lv = presLevel(s.z, x.thr);
    static const uint8_t col[4][3] = {{0, 255, 0}, {170, 230, 0}, {255, 110, 0}, {255, 0, 0}};
    float k = x.present ? 1.0f : 0.35f;
    for (int p = 0; p < lv; p++) one(c, p, col[p][0] * k, col[p][1] * k, col[p][2] * k);
    if (!lv) { uint32_t m = x.now % 2000; one(c, 0, 0, (m < 120) ? 200 : 8, 0); }  // idle heartbeat
  } else {
    int lv = rssiLevel(s.rssi);
    static const uint8_t col[5][3] = {{255, 0, 0}, {255, 0, 0}, {255, 110, 0}, {230, 220, 0}, {0, 255, 0}};
    if (!lv) { if ((x.now / 500) & 1) one(c, 0, 255, 0, 0); return; }
    for (int p = 0; p < lv; p++) one(c, p, col[lv][0], col[lv][1], col[lv][2]);
  }
}
// physical LED index for side (0 = hub / left, 1 = RX / right) and position p
static inline int phys(int sd, int p, bool flip) { int i = sd == 0 ? p : 7 - p; return flip ? 7 - i : i; }
}
