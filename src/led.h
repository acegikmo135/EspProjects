#pragma once
#include <Arduino.h>
// Onboard addressable RGB LED (WS2812 on GPIO48 for most ESP32-S3-DevKitC-1 boards, GPIO38 on some v1.1 boards).
namespace led {
enum Effect { FX_OFF = 0, FX_SOLID, FX_BREATHE, FX_RAINBOW, FX_POLICE, FX_FIRE, FX_BLINK, FX_NOTIFY, FX_COUNT };
extern const char* const effectNames[FX_COUNT];
void begin();
void loop();                                   // call every main-loop pass (self rate-limited)
void flash(uint8_t r, uint8_t g, uint8_t b, uint16_t ms = 400);   // short overlay (notifications); ignored when LED disabled
void set(uint8_t r, uint8_t g, uint8_t b);     // app override (Lua / torch); wins over the chosen effect
void off();                                    // app override: dark
void release();                                // drop the override (called when an app exits)
void applyConfig();                            // after pin / enable changed
}
