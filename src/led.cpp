#include "led.h"
#include "settings.h"
#include <math.h>

namespace led {
const char* const effectNames[FX_COUNT] = {"Off", "Solid colour", "Breathe", "Rainbow", "Police", "Fire / candle", "Blink", "Notifications only"};

static bool over = false; static uint8_t oR, oG, oB;
static uint32_t flashUntil = 0; static uint8_t fR, fG, fB;
static uint32_t lastFrame = 0; static int32_t lastRgb = -1; static int lastPin = -1;

static void hsv(float h, uint8_t& r, uint8_t& g, uint8_t& b) {       // s = v = 1
  h = fmodf(h, 360.0f) / 60.0f; int i = (int)h; float f = h - i, q = 1 - f;
  float R, G, B;
  switch (i) { case 0: R = 1; G = f; B = 0; break; case 1: R = q; G = 1; B = 0; break; case 2: R = 0; G = 1; B = f; break;
               case 3: R = 0; G = q; B = 1; break; case 4: R = f; G = 0; B = 1; break; default: R = 1; G = 0; B = q; }
  r = R * 255; g = G * 255; b = B * 255;
}
static void out(uint8_t r, uint8_t g, uint8_t b) {
  uint32_t k = cfg.ledBright; if (k > 100) k = 100;
  r = r * k / 100; g = g * k / 100; b = b * k / 100;
  int32_t rgb = (r << 16) | (g << 8) | b;
  if (rgb == lastRgb && cfg.ledPin == lastPin) return;
  if (lastPin >= 0 && lastPin != cfg.ledPin) neopixelWrite(lastPin, 0, 0, 0);
  lastRgb = rgb; lastPin = cfg.ledPin;
  neopixelWrite(cfg.ledPin, r, g, b);
}
void begin() { lastRgb = -1; lastPin = -1; out(0, 0, 0); }
void applyConfig() { lastRgb = -2; lastFrame = 0; if (!cfg.ledOn) { over = false; flashUntil = 0; } }
void flash(uint8_t r, uint8_t g, uint8_t b, uint16_t ms) { if (!cfg.ledOn) return; fR = r; fG = g; fB = b; flashUntil = millis() + ms; }
void set(uint8_t r, uint8_t g, uint8_t b) { over = true; oR = r; oG = g; oB = b; }
void off() { set(0, 0, 0); }
void release() { over = false; }

void loop() {
  uint32_t now = millis();
  if (now - lastFrame < 33) return;
  lastFrame = now;
  if (!cfg.ledOn) { out(0, 0, 0); return; }
  if (flashUntil && (int32_t)(flashUntil - now) > 0) { out(fR, fG, fB); return; }
  flashUntil = 0;
  if (over) { out(oR, oG, oB); return; }
  uint8_t r = (cfg.ledColor >> 16) & 255, g = (cfg.ledColor >> 8) & 255, b = cfg.ledColor & 255;
  float t = now / 1000.0f;
  switch (cfg.ledEffect) {
    case FX_SOLID: out(r, g, b); break;
    case FX_BREATHE: { float k = (1 - cosf(t * 2.0f)) / 2; k = k * k; out(r * k, g * k, b * k); break; }
    case FX_RAINBOW: { uint8_t R, G, B; hsv(t * 60, R, G, B); out(R, G, B); break; }
    case FX_POLICE: { int p = (now / 120) % 8; if (p == 0 || p == 2) out(255, 0, 0); else if (p == 4 || p == 6) out(0, 0, 255); else out(0, 0, 0); break; }
    case FX_FIRE: { float k = 0.35f + 0.65f * (0.5f + 0.5f * sinf(t * 9) * sinf(t * 5.3f + 1)) ; k *= 0.6f + 0.4f * ((esp_random() & 255) / 255.0f); out(255 * k, 90 * k, 8 * k); break; }
    case FX_BLINK: out((now / 500) % 2 ? 0 : r, (now / 500) % 2 ? 0 : g, (now / 500) % 2 ? 0 : b); break;
    default: out(0, 0, 0);
  }
}
}  // namespace led
