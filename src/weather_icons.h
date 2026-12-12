#pragma once
#include "gfx.h"
// WMO weather code -> small procedural icon
inline void drawWeatherIcon(int code, int cx, int cy, int s, uint16_t bgc) {
  using gfx::fb;
  float u = s / 24.0f;
  auto cloud = [&](int x, int y, uint16_t c) {
    fb.fillSmoothCircle(x - (int)(5 * u), y + (int)(2 * u), (int)(5 * u), c, bgc); fb.fillSmoothCircle(x + (int)(1 * u), y - (int)(2 * u), (int)(6.5f * u), c, bgc);
    fb.fillSmoothCircle(x + (int)(7 * u), y + (int)(2 * u), (int)(4.5f * u), c, bgc); fb.fillRect(x - (int)(5 * u), y + (int)(2 * u), (int)(12 * u), (int)(5 * u), c);
  };
  uint16_t sun = RGB(255, 202, 40), gray = RGB(176, 190, 197), rain = RGB(66, 165, 245), white = 0xFFFF;
  if (code == 0 || code == 1) {
    fb.fillSmoothCircle(cx, cy, (int)(6 * u), sun, bgc);
    for (int k = 0; k < 8; k++) { float a = k * 0.785398f; fb.drawWideLine(cx + 9 * u * cosf(a), cy + 9 * u * sinf(a), cx + 12 * u * cosf(a), cy + 12 * u * sinf(a), 2, sun, bgc); }
  } else if (code == 2) {
    fb.fillSmoothCircle(cx - (int)(4 * u), cy - (int)(4 * u), (int)(5 * u), sun, bgc); cloud(cx + (int)(1 * u), cy + (int)(3 * u), gray);
  } else if (code == 3 || code == 45 || code == 48) {
    cloud(cx, cy, gray);
  } else if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) {
    cloud(cx, cy - (int)(3 * u), gray);
    for (int k = 0; k < 3; k++) fb.drawWideLine(cx - 6 * u + k * 6 * u, cy + 6 * u, cx - 8 * u + k * 6 * u, cy + 11 * u, 2, rain, bgc);
  } else if ((code >= 71 && code <= 77) || code == 85 || code == 86) {
    cloud(cx, cy - (int)(3 * u), gray);
    for (int k = 0; k < 3; k++) fb.fillCircle(cx - 6 * u + k * 6 * u, cy + 9 * u, max(1, (int)(1.6f * u)), white);
  } else if (code >= 95) {
    cloud(cx, cy - (int)(3 * u), RGB(120, 130, 140));
    fb.fillTriangle(cx + 1 * u, cy + 3 * u, cx - 4 * u, cy + 10 * u, cx + 1 * u, cy + 8 * u, sun); fb.fillTriangle(cx + 1 * u, cy + 8 * u, cx + 5 * u, cy + 3 * u, cx - 1 * u, cy + 13 * u, sun);
  } else cloud(cx, cy, gray);
}
inline const char* weatherText(int code) {
  if (code == 0) return "Clear"; if (code == 1) return "Mostly clear"; if (code == 2) return "Partly cloudy"; if (code == 3) return "Overcast";
  if (code == 45 || code == 48) return "Fog"; if (code >= 51 && code <= 57) return "Drizzle"; if (code >= 61 && code <= 67) return "Rain";
  if (code >= 71 && code <= 77) return "Snow"; if (code >= 80 && code <= 82) return "Showers"; if (code == 85 || code == 86) return "Snow showers";
  if (code >= 95) return "Thunderstorm"; return "Cloudy";
}
