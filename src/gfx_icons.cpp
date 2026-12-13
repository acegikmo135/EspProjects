// Procedural glyph icons, drawn on a 24-unit grid with anti-aliased primitives.
// `bg` is the colour behind the glyph (used only for knock-out details such as the holes of a calculator).
#include "gfx.h"
#include "icons.h"
#include <math.h>

extern const uint8_t iconMasks[][48 * 48];
extern const int iconMaskCount;

namespace gfx {
void icon(int id, int cx, int cy, int s, uint16_t fg, uint16_t bg) {
  if (id >= 1 && id <= iconMaskCount) {                         // downloaded Material Symbols glyph (baked by tools/gen_icons.py)
    int box = (int)(s * 0.95f + 0.5f); if (box < 6) box = 6;
    maskBlit(iconMasks[id - 1], 48, 48, cx - box / 2, cy - box / 2, box, box, fg);
    return;
  }
  float u = s / 24.0f;
  float w = max(1.3f, 2.0f * u);                 // stroke width
  auto X = [&](float v) { return cx + v * u; };
  auto Y = [&](float v) { return cy + v * u; };
  auto L = [&](float x0, float y0, float x1, float y1, float ww = -1) { line(X(x0), Y(y0), X(x1), Y(y1), ww < 0 ? w : ww, fg); };
  auto D = [&](float x, float y, float r, uint16_t c) { disc((int)lroundf(X(x)), (int)lroundf(Y(y)), r * u, c); };
  auto SQ = [&](float x, float y, float ww, float hh, float r, uint16_t c) { squircle((int)lroundf(X(x)), (int)lroundf(Y(y)), max(1, (int)lroundf(ww * u)), max(1, (int)lroundf(hh * u)), (int)lroundf(r * u), c); };
  auto ARC = [&](float x, float y, float r, float a0, float a1, float ww = -1) { float t = (ww < 0 ? w : ww) * 0.5f; arc((int)lroundf(X(x)), (int)lroundf(Y(y)), r * u + t, r * u - t, a0, a1, fg); };
  switch (id) {
    case IC_WIFI:
      for (int k = 0; k < 3; k++) ARC(0, 8, 4.5f + k * 4.2f, 228, 312);
      D(0, 8, 1.7f, fg); break;
    case IC_BT:
      L(-5, -5, 5, 5); L(5, 5, 0, 10); L(0, 10, 0, -10); L(0, -10, 5, -5); L(5, -5, -5, 5); break;
    case IC_SETTINGS:
      for (int k = 0; k < 8; k++) { float a = k * 0.785398f; L(8.2f * cosf(a), 8.2f * sinf(a), 10.6f * cosf(a), 10.6f * sinf(a), 3.4f * u); }
      ring((int)lroundf(X(0)), (int)lroundf(Y(0)), 9.0f * u, 3.6f * u, fg); break;
    case IC_FOLDER:
      SQ(-11, -8, 9, 6, 2, fg); SQ(-11, -5.5f, 22, 15.5f, 3.2f, fg); break;
    case IC_STORE:
      L(-7, 9, 0, -9); L(0, -9, 7, 9); L(-4.4f, 3, 4.4f, 3); break;
    case IC_CLOCK: case IC_TIME:
      ring((int)lroundf(X(0)), (int)lroundf(Y(0)), 11 * u, 11 * u - w, fg); L(0, 0, 0, -6); L(0, 0, 4.5f, 2.6f); break;
    case IC_WEATHER:
      D(-3.5f, -3.5f, 4.6f, fg);
      for (int k = 0; k < 8; k++) { float a = k * 0.785398f; L(-3.5f + 7.2f * cosf(a), -3.5f + 7.2f * sinf(a), -3.5f + 9.4f * cosf(a), -3.5f + 9.4f * sinf(a), max(1.2f, 1.5f * u)); }
      D(-1, 5.5f, 4.6f, bg); D(-1, 5.5f, 4.0f, fg); D(3.6f, 3.8f, 5.6f, bg); D(3.6f, 3.8f, 5.0f, fg); D(8, 6.5f, 3.8f, bg); D(8, 6.5f, 3.2f, fg); SQ(-1, 6, 9, 4, 0, fg); break;
    case IC_NOTES:
      SQ(-8, -10, 16, 20, 3.5f, fg);
      for (int k = 0; k < 3; k++) squircle((int)lroundf(X(-4.5f)), (int)lroundf(Y(-5.5f + k * 4.6f)), max(2, (int)lroundf(9 * u)), max(1, (int)lroundf(1.6f * u)), 1, bg); break;
    case IC_CALC:
      SQ(-8, -10, 16, 20, 3.5f, fg); SQ(-5, -7.5f, 10, 4.5f, 1.2f, bg);
      for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) SQ(-5 + c * 3.8f, -1.2f + r * 3.8f, 2.4f, 2.4f, 0.8f, bg); break;
    case IC_SNAKE:
      L(-8, 5, -3, 5, 3.6f * u); L(-3, 5, -3, -1, 3.6f * u); L(-3, -1, 4, -1, 3.6f * u); L(4, -1, 4, -7, 3.6f * u); D(4.6f, -8, 2.4f, fg); break;
    case IC_2048:
      SQ(-10, -10, 20, 20, 5.0f, fg); text(cx, cy + 1, "2", F_MED, bg, 1); break;
    case IC_PHONE:
      SQ(-6, -10.5f, 12, 21, 3.2f, fg); SQ(-4.2f, -8, 8.4, 13.5f, 1.2f, bg); D(0, 8.1f, 1.1f, bg); break;
    case IC_INFO:
      D(0, 0, 11, fg); D(0, -5, 1.5f, bg); SQ(-1.1f, -1.8f, 2.2f, 8.6f, 1.1f, bg); break;
    case IC_BACK:
      L(3.5f, -8, -4, 0, w * 1.25f); L(-4, 0, 3.5f, 8, w * 1.25f); break;
    case IC_CHEV:
      L(-3, -7, 3.5f, 0, w * 1.15f); L(3.5f, 0, -3, 7, w * 1.15f); break;
    case IC_CHEV_UP:
      L(-7, 3, 0, -3.5f, w * 1.15f); L(0, -3.5f, 7, 3, w * 1.15f); break;
    case IC_HOME:
      tri(X(0), Y(-10), X(-11), Y(0), X(11), Y(0), fg); SQ(-7.5f, -1, 15, 11, 2.2f, fg); SQ(-2, 4, 4, 6, 1, bg); break;
    case IC_RECENT:
      squircleRing((int)lroundf(X(-6)), (int)lroundf(Y(-3)), (int)lroundf(14 * u), (int)lroundf(14 * u), (int)lroundf(3.4f * u), max(1, (int)lroundf(1.6f * u)), fg);
      squircleRing((int)lroundf(X(-8)), (int)lroundf(Y(-6)), (int)lroundf(14 * u), (int)lroundf(14 * u), (int)lroundf(3.4f * u), max(1, (int)lroundf(1.6f * u)), fg); break;
    case IC_LOCK:
      SQ(-8, -1, 16, 12, 3.2f, fg); ARC(0, -2, 5, 180, 360, w * 1.1f); L(-5, -2, -5, -0.5f, w * 1.1f); L(5, -2, 5, -0.5f, w * 1.1f); D(0, 4.4f, 1.5f, bg); break;
    case IC_WEB: case IC_GLOBE: {
      ring((int)lroundf(X(0)), (int)lroundf(Y(0)), 10.6f * u, 10.6f * u - w * 0.9f, fg); L(-10, 0, 10, 0, w * 0.9f); L(0, -10, 0, 10, w * 0.9f);
      for (int k = 0; k < 16; k++) { float a0 = k * 0.392699f, a1 = (k + 1) * 0.392699f; L(5.2f * cosf(a0), 10 * sinf(a0), 5.2f * cosf(a1), 10 * sinf(a1), w * 0.8f); }
      break; }
    case IC_SD:
      SQ(-8, -10, 16, 20, 2.6f, fg); tri(X(-8.5f), Y(-10.5f), X(-8.5f), Y(-4.5f), X(-2.5f), Y(-10.5f), bg);
      for (int k = 0; k < 3; k++) SQ(-4.5f + k * 3.6f, -8.5f, 1.8f, 5.5f, 0.6f, bg); break;
    case IC_APP:
      for (int r = 0; r < 2; r++) for (int c = 0; c < 2; c++) SQ(-10 + c * 11, -10 + r * 11, 9, 9, 3, fg); break;
    case IC_DOWNLOAD:
      L(0, -9, 0, 4); L(-6, -2, 0, 5); L(6, -2, 0, 5); L(-9, 10, 9, 10); break;
    case IC_TRASH:
      SQ(-7, -5, 14, 15.5f, 2.6f, fg); L(-9.5f, -7.5f, 9.5f, -7.5f, w * 1.1f); SQ(-3, -11, 6, 3, 1.2f, fg);
      for (int k = 0; k < 3; k++) SQ(-4 + k * 3.6f, -2, 1.5f, 9, 0.7f, bg); break;
    case IC_PLUS: L(0, -9, 0, 9, w * 1.15f); L(-9, 0, 9, 0, w * 1.15f); break;
    case IC_CHECK: L(-8, 0.5f, -3, 6, w * 1.3f); L(-3, 6, 8.5f, -6.5f, w * 1.3f); break;
    case IC_CLOSE: L(-7, -7, 7, 7, w * 1.15f); L(-7, 7, 7, -7, w * 1.15f); break;
    case IC_SYNC:
      ARC(0, 0, 8.5f, 200, 340); ARC(0, 0, 8.5f, 20, 160);
      tri(X(10.5f), Y(-1.5f), X(5.5f), Y(-2.2f), X(8.6f), Y(2.8f), fg); tri(X(-10.5f), Y(1.5f), X(-5.5f), Y(2.2f), X(-8.6f), Y(-2.8f), fg); break;
    case IC_BELL:
      D(0, -2.5f, 6.5f, fg); SQ(-6.5f, -2.5f, 13, 8.5f, 1.5f, fg); SQ(-9, 5, 18, 2.6f, 1.3f, fg); D(0, 10, 2.1f, fg); L(0, -9.5f, 0, -8, w); break;
    case IC_UPDATE:
      ring((int)lroundf(X(0)), (int)lroundf(Y(0)), 11 * u, 11 * u - w, fg); L(0, 6, 0, -5); L(-4.5f, -1, 0, -5.8f); L(4.5f, -1, 0, -5.8f); break;
    case IC_DISPLAY: case IC_SUN:
      D(0, 0, 4.8f, fg);
      for (int k = 0; k < 8; k++) { float a = k * 0.785398f; L(8 * cosf(a), 8 * sinf(a), 11 * cosf(a), 11 * sinf(a), w); } break;
    case IC_FILE:
      SQ(-7.5f, -10, 15, 20, 2.6f, fg); tri(X(0.5f), Y(-10.5f), X(8), Y(-3), X(0.5f), Y(-3), bg);
      for (int k = 0; k < 2; k++) SQ(-4, 3 + k * 3.6f, 8, 1.4f, 0.7f, bg); break;
    case IC_ANIM:
      ARC(0, 0, 8.6f, 40, 330); tri(X(5), Y(-11.5f), X(11.5f), Y(-5), X(2.5f), Y(-4.5f), fg); break;
    case IC_BOLT:
      tri(X(2.5f), Y(-11), X(-6.5f), Y(2), X(0.5f), Y(2), fg); tri(X(-0.5f), Y(2), X(6.5f), Y(-2), X(-2.5f), Y(11), fg); break;
    case IC_MOON:
      D(-1, 0, 9.5f, fg); D(4.5f, -3.5f, 8, bg); break;
    case IC_IMAGE:
      SQ(-10, -8, 20, 16, 3.5f, fg); tri(X(-10), Y(8), X(-3), Y(-1.5f), X(3), Y(8), bg); tri(X(-1), Y(8), X(4.5f), Y(0.5f), X(10), Y(8), bg); D(4.8f, -3.4f, 2.3f, bg); break;
    case IC_BULB:
      D(0, -3, 7.2f, fg); SQ(-3.4f, 3, 6.8f, 4.6f, 1.4f, fg); SQ(-2.4f, 8, 4.8f, 2.4f, 1.1f, fg); break;
    case IC_TEXT:
      text(cx - 1, cy + 1, "Aa", F_SEMI, fg, 1); break;
    default: break;
  }
}
}  // namespace gfx
