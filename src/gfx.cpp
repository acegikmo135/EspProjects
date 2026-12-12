#include "gfx.h"
#include "icons.h"
#include <math.h>

namespace gfx {
TFT_eSPI tft;
TFT_eSprite fb(&tft);
uint16_t* px = nullptr;

static int dx0 = 0, dy0 = 0, dx1 = -1, dy1 = -1;   // dirty rect (inclusive)

bool begin() {
  tft.init();                 // HSPI port selected via -DUSE_HSPI_PORT=1
  tft.invertDisplay(true);    // required by this ILI9341 panel
  tft.setRotation(0);
  tft.fillScreen(TFT_BLACK);
  fb.setColorDepth(16);
  fb.setAttribute(PSRAM_ENABLE, true);
  if (!fb.createSprite(SCR_W, SCR_H)) return false;
  px = (uint16_t*)fb.getPointer();
  fb.fillSprite(col::BG);
  dirtyAll();
  return px != nullptr;
}

void dirty(int x, int y, int w, int h) {
  if (w <= 0 || h <= 0) return;
  int x1 = x + w - 1, y1 = y + h - 1;
  if (x < 0) x = 0; if (y < 0) y = 0;
  if (x1 >= SCR_W) x1 = SCR_W - 1; if (y1 >= SCR_H) y1 = SCR_H - 1;
  if (x > x1 || y > y1) return;
  if (dx1 < dx0) { dx0 = x; dy0 = y; dx1 = x1; dy1 = y1; return; }
  if (x < dx0) dx0 = x; if (y < dy0) dy0 = y; if (x1 > dx1) dx1 = x1; if (y1 > dy1) dy1 = y1;
}
void dirtyAll() { dx0 = 0; dy0 = 0; dx1 = SCR_W - 1; dy1 = SCR_H - 1; }
bool isDirty() { return dx1 >= dx0; }
void markClean() { dx0 = dy0 = 0; dx1 = dy1 = -1; }
void dim(int y, int h) {
  uint16_t* p = px + y * SCR_W; int n = h * SCR_W;
  for (int i = 0; i < n; i++) { uint16_t v = __builtin_bswap16(p[i]); v = (v >> 1) & 0x7BEF; p[i] = __builtin_bswap16(v); }
}

void flushRect(int x, int y, int w, int h) {
  if (!px || w <= 0 || h <= 0) return;
  tft.startWrite();
  tft.setAddrWindow(x, y, w, h);
  if (w == SCR_W) {
    tft.pushPixels(px + y * SCR_W, (uint32_t)w * h);
  } else {
    for (int r = 0; r < h; r++) tft.pushPixels(px + (y + r) * SCR_W + x, w);
  }
  tft.endWrite();
}

void flush() {
  if (!isDirty()) return;
  flushRect(dx0, dy0, dx1 - dx0 + 1, dy1 - dy0 + 1);
  dx0 = dy0 = 0; dx1 = dy1 = -1;
}

// ------------------------------------------------------------------ text
static const GFXfont* fontFor(FontId f) {
  switch (f) {
    case F_SMALL: return &FreeSans9pt7b;
    case F_MED:   return &FreeSans12pt7b;
    case F_BIG:   return &FreeSansBold18pt7b;
    case F_HUGE:  return &FreeSansBold24pt7b;
    default:      return nullptr;
  }
}
void setFont(FontId f) {
  const GFXfont* g = fontFor(f);
  if (g) fb.setFreeFont(g); else fb.setTextFont(1);
}
int fontH(FontId f) {
  switch (f) { case F_TINY: return 8; case F_SMALL: return 13; case F_MED: return 17; case F_BIG: return 26; default: return 34; }
}
int textW(const String& s, FontId f) { setFont(f); return fb.textWidth(s); }

String fit(const String& s, int maxW, FontId f) {
  if (textW(s, f) <= maxW) return s;
  String t = s;
  while (t.length() > 1 && textW(t + "..", f) > maxW) t.remove(t.length() - 1);
  return t + "..";
}

static String clean(const String& s, bool keepNl = false) {      // fonts only have ASCII 0x20..0x7E
  String o; o.reserve(s.length());
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    if (c >= 0x20 && c < 0x7F) o += (char)c;
    else if (c == '\t') o += ' ';
    else if (c == '\n' && keepNl) o += '\n';
    else if (c >= 0xC0) o += '?';   // lead byte of a UTF-8 sequence
  }
  return o;
}

void text(int x, int y, const String& s0, FontId f, uint16_t c, int align) {
  String s = clean(s0);
  setFont(f);
  fb.setTextColor(c);
  fb.setTextDatum(align == 0 ? ML_DATUM : align == 1 ? MC_DATUM : MR_DATUM);
  if (f == F_TINY) fb.drawString(s, x, y, 1);
  else fb.drawString(s, x, y);
}
void textBox(int x, int y, int w, int h, const String& s, FontId f, uint16_t c, int align) {
  int tx = align == 0 ? x : align == 1 ? x + w / 2 : x + w;
  text(tx, y + h / 2, s, f, c, align);
}
void wrap(const String& s0, int maxW, FontId f, std::vector<String>& out) {
  String s = clean(s0, true);
  int i = 0, n = s.length();
  String line;
  while (i <= n) {
    // next word
    int j = i;
    while (j < n && s[j] != ' ' && s[j] != '\n') j++;
    String word = s.substring(i, j);
    bool nl = (j < n && s[j] == '\n');
    String test = line.length() ? line + " " + word : word;
    if (textW(test, f) <= maxW || line.length() == 0) {
      // very long single word: hard break
      while (line.length() == 0 && textW(word, f) > maxW && word.length() > 1) {
        int k = word.length();
        while (k > 1 && textW(word.substring(0, k), f) > maxW) k--;
        out.push_back(word.substring(0, k)); word = word.substring(k);
      }
      line = line.length() ? line + " " + word : word;
    } else { out.push_back(line); line = word; }
    if (nl) { out.push_back(line); line = ""; }
    i = j + 1;
  }
  if (line.length()) out.push_back(line);
}

// ------------------------------------------------------------------ shapes
void rrect(int x, int y, int w, int h, int r, uint16_t c, uint16_t bg) {
  if (r > w / 2) r = w / 2; if (r > h / 2) r = h / 2;
  if (r < 2) fb.fillRect(x, y, w, h, c); else fb.fillSmoothRoundRect(x, y, w, h, r, c, bg);
}
void rrectO(int x, int y, int w, int h, int r, uint16_t c) { fb.drawRoundRect(x, y, w, h, r, c); }
void circle(int x, int y, int r, uint16_t c, uint16_t bg) { fb.fillSmoothCircle(x, y, r, c, bg); }

uint16_t blend(uint16_t a, uint16_t b, uint8_t al) {
  uint32_t ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  uint32_t br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  uint32_t r = (ar * al + br * (255 - al)) / 255, g = (ag * al + bg * (255 - al)) / 255, bl = (ab * al + bb * (255 - al)) / 255;
  return (r << 11) | (g << 5) | bl;
}

// ------------------------------------------------------------------ icons
static void thick(int x0, int y0, int x1, int y1, int w, uint16_t c) {
  fb.drawWideLine(x0, y0, x1, y1, w, c, col::BG);
}
void icon(int id, int cx, int cy, int s, uint16_t fg, uint16_t bg) {
  float u = s / 24.0f;                  // 24-unit grid
  auto X = [&](float v) { return (int)(cx + v * u); };
  auto Y = [&](float v) { return (int)(cy + v * u); };
  int w = max(1, (int)(2 * u + 0.5f));
  switch (id) {
    case IC_WIFI:
      for (int k = 0; k < 3; k++) { int r = (int)((5 + k * 5) * u); fb.drawArc(cx, Y(7), r, max(1, r - w), 135, 225, fg, bg, true); }
      fb.fillCircle(cx, Y(7), max(1, (int)(1.6f * u)), fg); break;
    case IC_BT:
      thick(X(0), Y(-10), X(0), Y(10), w, fg); thick(X(-5), Y(-5), X(5), Y(5), w, fg); thick(X(-5), Y(5), X(5), Y(-5), w, fg);
      thick(X(0), Y(-10), X(5), Y(-5), w, fg); thick(X(0), Y(10), X(5), Y(5), w, fg); break;
    case IC_SETTINGS:
      for (int k = 0; k < 8; k++) { float a = k * 0.785398f; thick(X(8 * cosf(a)), Y(8 * sinf(a)), X(11 * cosf(a)), Y(11 * sinf(a)), (int)(3.2f * u), fg); }
      fb.fillSmoothCircle(cx, cy, (int)(8.5f * u), fg, bg); fb.fillSmoothCircle(cx, cy, (int)(3.6f * u), bg, fg); break;
    case IC_FOLDER:
      rrect(X(-11), Y(-7), (int)(9 * u), (int)(5 * u), 2, fg, bg); rrect(X(-11), Y(-4), (int)(22 * u), (int)(14 * u), 3, fg, bg); break;
    case IC_STORE:
      rrect(X(-9), Y(-4), (int)(18 * u), (int)(15 * u), 3, fg, bg);
      fb.drawArc(cx, Y(-4), (int)(5.5f * u), (int)(3.5f * u), 90, 270, fg, bg, true);
      fb.fillTriangle(X(-2), Y(1), X(-2), Y(8), X(4), Y(4), bg); break;
    case IC_CLOCK:
      fb.drawArc(cx, cy, (int)(11 * u), (int)(9 * u), 0, 360, fg, bg, true);
      thick(cx, cy, cx, Y(-6), w, fg); thick(cx, cy, X(4.5f), Y(2.5f), w, fg); break;
    case IC_WEATHER:
      fb.fillSmoothCircle(X(-3), Y(-3), (int)(5 * u), fg, bg);
      for (int k = 0; k < 8; k++) { float a = k * 0.785398f; thick(X(-3 + 7 * cosf(a)), Y(-3 + 7 * sinf(a)), X(-3 + 10 * cosf(a)), Y(-3 + 10 * sinf(a)), max(1, w - 1), fg); }
      fb.fillSmoothCircle(X(1), Y(5), (int)(4.5f * u), fg, bg); fb.fillSmoothCircle(X(7), Y(6), (int)(3.5f * u), fg, bg);
      fb.fillRect(X(1), Y(6), (int)(6 * u), (int)(3 * u), fg); break;
    case IC_NOTES:
      rrect(X(-8), Y(-10), (int)(16 * u), (int)(20 * u), 3, fg, bg);
      for (int k = 0; k < 4; k++) fb.fillRect(X(-5), Y(-6 + k * 4.5f), (int)(10 * u), max(1, (int)(1.5f * u)), bg); break;
    case IC_CALC:
      rrect(X(-8), Y(-10), (int)(16 * u), (int)(20 * u), 3, fg, bg); fb.fillRect(X(-5), Y(-7), (int)(10 * u), (int)(4 * u), bg);
      for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) fb.fillRect(X(-5 + c * 4), Y(-1 + r * 4), (int)(2.5f * u), (int)(2.5f * u), bg); break;
    case IC_SNAKE:
      for (int k = 0; k < 4; k++) fb.fillRect(X(-9 + k * 4.5f), Y(2), (int)(4 * u), (int)(4 * u), fg);
      fb.fillRect(X(5), Y(-3), (int)(4 * u), (int)(5 * u), fg); fb.fillRect(X(-1), Y(-8), (int)(10 * u), (int)(4 * u), fg);
      fb.fillRect(X(-5), Y(-8), (int)(4 * u), (int)(4 * u), fg); break;
    case IC_2048:
      rrect(X(-10), Y(-10), (int)(20 * u), (int)(20 * u), 4, fg, bg); text(cx, cy + 1, "2048", F_TINY, bg, 1); break;
    case IC_PHONE:
      rrect(X(-6), Y(-10), (int)(12 * u), (int)(20 * u), 3, fg, bg); fb.fillRect(X(-4), Y(-7), (int)(8 * u), (int)(12 * u), bg);
      fb.fillCircle(cx, Y(7.5f), max(1, (int)(1.3f * u)), bg); break;
    case IC_INFO:
      fb.fillSmoothCircle(cx, cy, (int)(11 * u), fg, bg); fb.fillRect(X(-1), Y(-1), max(2, (int)(2.4f * u)), (int)(8 * u), bg);
      fb.fillCircle(cx, Y(-5), max(1, (int)(1.5f * u)), bg); break;
    case IC_BACK:
      thick(X(4), Y(-8), X(-4), Y(0), w + 1, fg); thick(X(-4), Y(0), X(4), Y(8), w + 1, fg); break;
    case IC_HOME: fb.drawArc(cx, cy, (int)(8 * u), (int)(5.8f * u), 0, 360, fg, bg, true); break;
    case IC_RECENT: fb.drawRoundRect(X(-7), Y(-7), (int)(14 * u), (int)(14 * u), 2, fg); fb.drawRoundRect(X(-6), Y(-6), (int)(12 * u), (int)(12 * u), 2, fg); break;
    case IC_LOCK:
      rrect(X(-8), Y(-1), (int)(16 * u), (int)(11 * u), 3, fg, bg);
      fb.drawArc(cx, Y(-1), (int)(6 * u), (int)(4 * u), 90, 270, fg, bg, true); break;
    case IC_WEB:
      fb.drawArc(cx, cy, (int)(11 * u), (int)(9 * u), 0, 360, fg, bg, true);
      fb.drawFastHLine(X(-10), cy, (int)(20 * u), fg); fb.drawEllipse(cx, cy, (int)(5 * u), (int)(10 * u), fg); break;
    case IC_SD:
      fb.fillRect(X(-8), Y(-10), (int)(16 * u), (int)(20 * u), fg); fb.fillTriangle(X(-8), Y(-10), X(-8), Y(-5), X(-3), Y(-10), bg);
      for (int k = 0; k < 3; k++) fb.fillRect(X(-4 + k * 4), Y(-8), max(1, (int)(2 * u)), (int)(5 * u), bg); break;
    case IC_APP:
      for (int r = 0; r < 2; r++) for (int c = 0; c < 2; c++) rrect(X(-10 + c * 11), Y(-10 + r * 11), (int)(9 * u), (int)(9 * u), 3, fg, bg); break;
    case IC_DOWNLOAD:
      thick(cx, Y(-9), cx, Y(4), w + 1, fg); thick(X(-6), Y(-2), cx, Y(5), w + 1, fg); thick(X(6), Y(-2), cx, Y(5), w + 1, fg);
      fb.fillRect(X(-9), Y(9), (int)(18 * u), max(2, (int)(2.4f * u)), fg); break;
    case IC_TRASH:
      fb.fillRect(X(-7), Y(-6), (int)(14 * u), (int)(16 * u), fg); fb.fillRect(X(-10), Y(-9), (int)(20 * u), (int)(2.4f * u), fg); fb.fillRect(X(-3), Y(-11), (int)(6 * u), (int)(3 * u), fg);
      for (int k = 0; k < 3; k++) fb.fillRect(X(-4 + k * 4), Y(-3), max(1, (int)(1.6f * u)), (int)(10 * u), bg); break;
    case IC_PLUS: thick(cx, Y(-9), cx, Y(9), w + 1, fg); thick(X(-9), cy, X(9), cy, w + 1, fg); break;
    case IC_CHECK: thick(X(-9), Y(0), X(-3), Y(7), w + 1, fg); thick(X(-3), Y(7), X(9), Y(-7), w + 1, fg); break;
    case IC_CLOSE: thick(X(-7), Y(-7), X(7), Y(7), w + 1, fg); thick(X(-7), Y(7), X(7), Y(-7), w + 1, fg); break;
    case IC_SYNC:
      fb.drawArc(cx, cy, (int)(9 * u), (int)(7 * u), 20, 160, fg, bg, true); fb.drawArc(cx, cy, (int)(9 * u), (int)(7 * u), 200, 340, fg, bg, true);
      fb.fillTriangle(X(9), Y(-2), X(5), Y(-2), X(8), Y(3), fg); fb.fillTriangle(X(-9), Y(2), X(-5), Y(2), X(-8), Y(-3), fg); break;
    case IC_BELL:
      fb.fillSmoothCircle(cx, Y(-2), (int)(7 * u), fg, bg); fb.fillRect(X(-7), Y(-2), (int)(14 * u), (int)(8 * u), fg); fb.fillRect(X(-9), Y(6), (int)(18 * u), (int)(2.4f * u), fg);
      fb.fillCircle(cx, Y(10), (int)(2 * u), fg); break;
    case IC_UPDATE:
      fb.drawArc(cx, cy, (int)(11 * u), (int)(9 * u), 0, 360, fg, bg, true); thick(cx, Y(6), cx, Y(-5), w, fg);
      thick(X(-4), Y(-1), cx, Y(-6), w, fg); thick(X(4), Y(-1), cx, Y(-6), w, fg); break;
    case IC_DISPLAY:
      fb.fillSmoothCircle(cx, cy, (int)(5 * u), fg, bg);
      for (int k = 0; k < 8; k++) { float a = k * 0.785398f; thick(X(8 * cosf(a)), Y(8 * sinf(a)), X(11 * cosf(a)), Y(11 * sinf(a)), w, fg); } break;
    case IC_TIME:
      fb.drawArc(cx, cy, (int)(11 * u), (int)(9 * u), 0, 360, fg, bg, true); thick(cx, cy, cx, Y(-6), w, fg); thick(cx, cy, X(5), cy, w, fg); break;
    case IC_FILE:
      fb.fillRect(X(-7), Y(-10), (int)(14 * u), (int)(20 * u), fg); fb.fillTriangle(X(1), Y(-10), X(7), Y(-4), X(1), Y(-4), bg); break;
    case IC_ANIM:
      fb.drawArc(cx, cy, (int)(10 * u), (int)(8 * u), 30, 330, fg, bg, true); fb.fillTriangle(X(4), Y(-10), X(10), Y(-4), X(3), Y(-4), fg); break;
    case IC_BOLT:
      fb.fillTriangle(X(2), Y(-11), X(-6), Y(2), X(0), Y(2), fg); fb.fillTriangle(X(0), Y(2), X(6), Y(-2), X(-2), Y(11), fg); break;
    case IC_CHEV:
      thick(X(-3), Y(-6), X(3), Y(0), w, fg); thick(X(3), Y(0), X(-3), Y(6), w, fg); break;
    default: break;
  }
}

// ------------------------------------------------------------------ transitions
uint16_t* allocSnap() { return (uint16_t*)ps_malloc((size_t)SCR_W * SCR_H * 2); }
void snapshot(uint16_t* dst) { if (dst && px) memcpy(dst, px, (size_t)SCR_W * SCR_H * 2); }

static void pushStrip(const uint16_t* src, int srcX, int dstX, int w, int y0, int h) {
  if (w <= 0) return;
  tft.startWrite();
  tft.setAddrWindow(dstX, y0, w, h);
  for (int r = 0; r < h; r++) tft.pushPixels(src + (y0 + r) * SCR_W + srcX, w);
  tft.endWrite();
}

// push=true : new screen (in fb) slides in from the right over `snap`
// push=false: old screen (`snap`) slides out to the right revealing fb
void transitionSlide(const uint16_t* snap, bool push, int y0, int h, int steps) {
  if (!snap || !px) return;
  int prev = 0;
  for (int i = 1; i <= steps; i++) {
    float t = (float)i / steps; t = 1 - (1 - t) * (1 - t);        // ease-out
    int o = (int)(t * SCR_W); if (i == steps) o = SCR_W;
    if (push) {
      pushStrip(px, 0, SCR_W - o, o, y0, h);
    } else {
      int x0 = o;                                                   // leaving screen left edge
      pushStrip(snap, 0, x0, SCR_W - x0, y0, h);                   // moving part
      pushStrip(px, prev, prev, x0 - prev, y0, h);                  // newly uncovered part
    }
    prev = o;
  }
}

void setBacklight(uint8_t level) {
#if PIN_BL >= 0
  analogWrite(PIN_BL, level);
#else
  (void)level;
#endif
}
}  // namespace gfx
