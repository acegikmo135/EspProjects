#include "gfx.h"
#include "font.h"
#include "icons.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace col {
uint16_t BG = RGB(0, 0, 0), SURFACE = RGB(28, 28, 30), SURF2 = RGB(44, 44, 46), BAR = RGB(0, 0, 0), SEP = RGB(56, 56, 58),
         TEXT = RGB(255, 255, 255), TEXT2 = RGB(142, 142, 147), ACCENT = RGB(10, 132, 255), ACCENT2 = RGB(0, 95, 204),
         GOOD = RGB(48, 209, 88), WARN = RGB(255, 159, 10), BAD = RGB(255, 69, 58);
}

namespace gfx {
TFT_eSPI tft;
TFT_eSprite fb(&tft);
uint16_t* px = nullptr;
uint8_t wallpaper = 0;
static bool dark_ = true;

static int dx0 = 0, dy0 = 0, dx1 = -1, dy1 = -1;   // dirty rect (inclusive)
static int cy0 = 0, cy1 = SCR_H - 1;                 // vertical clip window

static inline uint16_t sw16(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }

// ------------------------------------------------------------------ theme
void setTheme(bool dark) {
  dark_ = dark;
  using namespace col;
  if (dark) {
    BG = RGB(0, 0, 0); SURFACE = RGB(28, 28, 30); SURF2 = RGB(44, 44, 46); BAR = RGB(0, 0, 0); SEP = RGB(56, 56, 58);
    TEXT = RGB(255, 255, 255); TEXT2 = RGB(142, 142, 147); ACCENT = RGB(10, 132, 255); ACCENT2 = RGB(0, 95, 204);
    GOOD = RGB(48, 209, 88); WARN = RGB(255, 159, 10); BAD = RGB(255, 69, 58);
  } else {
    BG = RGB(242, 242, 247); SURFACE = RGB(255, 255, 255); SURF2 = RGB(229, 229, 234); BAR = RGB(242, 242, 247); SEP = RGB(209, 209, 214);
    TEXT = RGB(0, 0, 0); TEXT2 = RGB(130, 130, 136); ACCENT = RGB(0, 122, 255); ACCENT2 = RGB(0, 81, 213);
    GOOD = RGB(52, 199, 89); WARN = RGB(255, 149, 0); BAD = RGB(255, 59, 48);
  }
}
bool isDark() { return dark_; }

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
  for (int i = 0; i < n; i++) { uint16_t v = sw16(p[i]); v = ((v >> 1) & 0x7BEF) + ((v >> 2) & 0x39E7); p[i] = sw16(v); }   // x * 0.75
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

// ------------------------------------------------------------------ colour helpers
uint16_t blend(uint16_t a, uint16_t b, uint8_t al) {
  uint32_t fg = ((uint32_t)a | ((uint32_t)a << 16)) & 0x07E0F81F, bg = ((uint32_t)b | ((uint32_t)b << 16)) & 0x07E0F81F;
  uint32_t a5 = (al + 4) >> 3;                       // 0..32
  uint32_t r = (((fg - bg) * a5 >> 5) + bg) & 0x07E0F81F;
  return (uint16_t)(r | (r >> 16));
}
uint16_t mix(uint16_t a, uint16_t b, float t) { return blend(b, a, (uint8_t)(constrain(t, 0.0f, 1.0f) * 255)); }
uint16_t lighten(uint16_t c, float amt) { return mix(c, 0xFFFF, amt); }
uint16_t darken(uint16_t c, float amt) { return mix(c, 0x0000, amt); }
static inline void rgbOf(uint16_t c, int& r, int& g, int& b) { r = (c >> 11) * 255 / 31; g = ((c >> 5) & 63) * 255 / 63; b = (c & 31) * 255 / 31; }

// ------------------------------------------------------------------ pixel plumbing
void clip(int y0, int y1) { cy0 = max(0, y0); cy1 = min(SCR_H - 1, y1); }
void unclip() { cy0 = 0; cy1 = SCR_H - 1; }

static inline void bpx(int x, int y, uint16_t c, uint8_t a) {
  if (a == 0 || (unsigned)x >= (unsigned)SCR_W || y < cy0 || y > cy1) return;
  uint16_t* p = px + y * SCR_W + x;
  *p = a == 255 ? sw16(c) : sw16(blend(c, sw16(*p), a));
}
static void span(int x, int y, int w, uint16_t c, uint8_t a) {      // horizontal run, clip-aware
  if (y < cy0 || y > cy1 || w <= 0) return;
  if (x < 0) { w += x; x = 0; } if (x + w > SCR_W) w = SCR_W - x;
  if (w <= 0) return;
  uint16_t* p = px + y * SCR_W + x;
  if (a == 255) { uint16_t v = sw16(c); for (int i = 0; i < w; i++) p[i] = v; }
  else for (int i = 0; i < w; i++) p[i] = sw16(blend(c, sw16(p[i]), a));
}
void fill(int x, int y, int w, int h, uint16_t c, uint8_t a) {
  if (w <= 0 || h <= 0) return;
  int y0 = max(y, cy0), y1 = min(y + h - 1, cy1);
  for (int r = y0; r <= y1; r++) span(x, r, w, c, a);
}

// vertical gradient with ordered dithering (RGB565 would otherwise show banding)
static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
static inline uint16_t ditherPx(int r, int g, int b, int x, int y) {      // r,g,b in 0..255 (scaled by 16 for fractions)
  int t = bayer[y & 3][x & 3];                   // 0..15
  int r5 = (r * 31 * 16 / 255 + t) >> 4, g6 = (g * 63 * 16 / 255 + t) >> 4, b5 = (b * 31 * 16 / 255 + t) >> 4;
  if (r5 > 31) r5 = 31; if (g6 > 63) g6 = 63; if (b5 > 31) b5 = 31;
  return (uint16_t)((r5 << 11) | (g6 << 5) | b5);
}
void gradV(int x, int y, int w, int h, uint16_t top, uint16_t bot) {
  int tr, tg, tb, br, bg_, bb; rgbOf(top, tr, tg, tb); rgbOf(bot, br, bg_, bb);
  for (int r = 0; r < h; r++) {
    int yy = y + r; if (yy < cy0 || yy > cy1) continue;
    int d = h > 1 ? r * 256 / (h - 1) : 0;
    int rr = tr + (br - tr) * d / 256, gg = tg + (bg_ - tg) * d / 256, bl = tb + (bb - tb) * d / 256;
    int x0 = max(0, x), x1 = min(SCR_W, x + w);
    uint16_t* p = px + yy * SCR_W;
    for (int xx = x0; xx < x1; xx++) p[xx] = sw16(ditherPx(rr, gg, bl, xx, yy));
  }
}

// ------------------------------------------------------------------ wallpapers
struct Wall { const char* name; uint16_t dark[3]; uint16_t light[3]; };
static const Wall walls[WALLPAPERS] = {
  {"Midnight", {RGB(3, 6, 16), RGB(10, 20, 44), RGB(26, 48, 88)},    {RGB(222, 233, 250), RGB(200, 216, 245), RGB(176, 200, 240)}},
  {"Dusk",     {RGB(14, 8, 24), RGB(52, 24, 62), RGB(124, 58, 78)},   {RGB(250, 226, 214), RGB(244, 196, 200), RGB(206, 180, 232)}},
  {"Lagoon",   {RGB(2, 14, 26), RGB(6, 48, 70), RGB(16, 104, 120)},   {RGB(206, 240, 244), RGB(160, 216, 234), RGB(130, 186, 232)}},
  {"Graphite", {RGB(8, 8, 10), RGB(24, 24, 28), RGB(48, 48, 54)},     {RGB(238, 238, 243), RGB(214, 214, 221), RGB(186, 186, 196)}},
};
const char* wallpaperName(int i) { return walls[i % WALLPAPERS].name; }
void drawWallpaper(int y, int h) {
  const Wall& w = walls[wallpaper % WALLPAPERS]; const uint16_t* c = dark_ ? w.dark : w.light;
  int half = SCR_H / 2;
  int a0 = max(y, 0), a1 = min(y + h, SCR_H);
  for (int row = a0; row < a1; row++) {
    uint16_t c0 = row < half ? c[0] : c[1], c1 = row < half ? c[1] : c[2];
    int seg0 = row < half ? 0 : half, segh = row < half ? half : SCR_H - half;
    int r0, g0, b0, r1, g1, b1; rgbOf(c0, r0, g0, b0); rgbOf(c1, r1, g1, b1);
    int d = (row - seg0) * 256 / segh;
    int rr = r0 + (r1 - r0) * d / 256, gg = g0 + (g1 - g0) * d / 256, bb = b0 + (b1 - b0) * d / 256;
    uint16_t* p = px + row * SCR_W;
    for (int xx = 0; xx < SCR_W; xx++) p[xx] = sw16(ditherPx(rr, gg, bb, xx, row));
  }
}

// ------------------------------------------------------------------ text
static const FFont* fnt(FontId f) {
  switch (f) {
    case F_TINY: return &font_tiny; case F_SMALL: return &font_small; case F_MED: return &font_med; case F_BIG: return &font_big;
    case F_HUGE: return &font_huge; case F_SEMI: return &font_semi; default: return &font_clock;
  }
}
int fontH(FontId f) { return fnt(f)->capH + 6; }

static String clean(const String& s, bool keepNl = false) {      // fonts cover ASCII 0x20..0x7E (+ degree sign as 0x7F)
  String o; o.reserve(s.length());
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    if (c >= 0x20 && c <= 0x7F) o += (char)c;
    else if (c == '\t') o += ' ';
    else if (c == '\n' && keepNl) o += '\n';
    else if (c == 0xC2 && i + 1 < s.length() && (uint8_t)s[i + 1] == 0xB0) { o += (char)0x7F; i++; }
    else if (c >= 0xC0) { o += '?'; while (i + 1 < s.length() && ((uint8_t)s[i + 1] & 0xC0) == 0x80) i++; }
  }
  return o;
}
static inline const FGlyph& G(const FFont* F, uint8_t ch) { if (ch < F->first || ch > F->last) ch = '?'; return F->g[ch - F->first]; }

int textW(const String& s0, FontId f) {
  String s = clean(s0); const FFont* F = fnt(f); int a = 0;
  for (size_t i = 0; i < s.length(); i++) a += G(F, (uint8_t)s[i]).adv16;
  return (a + 8) >> 4;
}
String fit(const String& s, int maxW, FontId f) {
  if (textW(s, f) <= maxW) return s;
  String t = s;
  while (t.length() > 1 && textW(t + "..", f) > maxW) t.remove(t.length() - 1);
  return t + "..";
}

void text(int x, int y, const String& s0, FontId f, uint16_t c, int align) {
  String s = clean(s0); const FFont* F = fnt(f);
  int w = textW(s0, f);
  int x0 = align == 0 ? x : align == 1 ? x - w / 2 : x - w;
  int base = y + F->capH / 2;
  int pen = x0 * 16;
  for (size_t i = 0; i < s.length(); i++) {
    const FGlyph& g = G(F, (uint8_t)s[i]);
    if (g.w) {
      int gx = ((pen + 8) >> 4) + g.xo, gy = base + g.yo;
      const uint8_t* b = F->bmp + g.off;
      for (int r = 0; r < g.h; r++) {
        int yy = gy + r; if (yy < cy0 || yy > cy1) { b += g.w; continue; }
        for (int q = 0; q < g.w; q++) { uint8_t a = b[q]; if (a > 6) bpx(gx + q, yy, c, a); }
        b += g.w;
      }
    }
    pen += g.adv16;
  }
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
    int j = i;
    while (j < n && s[j] != ' ' && s[j] != '\n') j++;
    String word = s.substring(i, j);
    bool nl = (j < n && s[j] == '\n');
    String test = line.length() ? line + " " + word : word;
    if (textW(test, f) <= maxW || line.length() == 0) {
      while (line.length() == 0 && textW(word, f) > maxW && word.length() > 1) {     // very long single word: hard break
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

// ------------------------------------------------------------------ squircle (continuous-corner rounded rectangle)
// Corner coverage tables are built once per radius from the superellipse |x|^5 + |y|^5 = r^5 (4x4 supersampling).
struct CornerTbl { int r; uint8_t* a; };
static CornerTbl tbls[20]; static int ntbl = 0;
static const uint8_t* corner(int r) {
  for (int i = 0; i < ntbl; i++) if (tbls[i].r == r) return tbls[i].a;
  uint8_t* a = (uint8_t*)malloc((size_t)r * r);
  if (!a) return nullptr;
  for (int j = 0; j < r; j++) for (int i = 0; i < r; i++) {                 // (i,j): pixel offset from the outer corner
    int in = 0;
    for (int sj = 0; sj < 4; sj++) for (int si = 0; si < 4; si++) {
      float dx = (r - (i + (si + 0.5f) / 4)) / r, dy = (r - (j + (sj + 0.5f) / 4)) / r;
      float x2 = dx * dx, y2 = dy * dy;
      if (x2 * dx + y2 * dy <= 1.0f) in++;
    }
    a[j * r + i] = (uint8_t)(in * 255 / 16);
  }
  if (ntbl < 20) tbls[ntbl++] = {r, a};
  return a;
}
// coverage (0..255) of pixel (px,py) relative to a w*h squircle with corner radius r
static inline int cover(const uint8_t* t, int r, int w, int h, int x, int y) {
  if (x < 0 || y < 0 || x >= w || y >= h) return 0;
  if (!t) return 255;
  int cx = x < r ? x : (x >= w - r ? w - 1 - x : -1), cyy = y < r ? y : (y >= h - r ? h - 1 - y : -1);
  if (cx < 0 || cyy < 0) return 255;
  return t[cyy * r + cx];
}
void squircleG(int x, int y, int w, int h, int r, uint16_t top, uint16_t bot, uint8_t alpha) {
  if (w <= 0 || h <= 0) return;
  r = r * 175 / 100; if (r > w / 2) r = w / 2; if (r > h / 2) r = h / 2;
  const uint8_t* t = r >= 2 ? corner(r) : nullptr; if (!t) r = 0;
  int tr, tg, tb, br, bg_, bb; rgbOf(top, tr, tg, tb); rgbOf(bot, br, bg_, bb);
  for (int row = 0; row < h; row++) {
    int yy = y + row; if (yy < cy0 || yy > cy1) continue;
    uint16_t c = top;
    if (top != bot) { int d = h > 1 ? row * 256 / (h - 1) : 0; c = RGB(tr + (br - tr) * d / 256, tg + (bg_ - tg) * d / 256, tb + (bb - tb) * d / 256); }
    int ay = row < r ? row : (row >= h - r ? h - 1 - row : -1);
    if (ay < 0 || r == 0) { span(x, yy, w, c, alpha); continue; }
    span(x + r, yy, w - 2 * r, c, alpha);
    const uint8_t* tr_ = t + ay * r;
    for (int i = 0; i < r; i++) {
      uint8_t a = tr_[i]; if (!a) continue;
      if (alpha != 255) a = a * alpha / 255;
      bpx(x + i, yy, c, a); bpx(x + w - 1 - i, yy, c, a);
    }
  }
}
void squircle(int x, int y, int w, int h, int r, uint16_t c, uint8_t a) { squircleG(x, y, w, h, r, c, c, a); }
void squircleRing(int x, int y, int w, int h, int r, int t, uint16_t c, uint8_t alpha) {
  if (w <= 0 || h <= 0 || t <= 0) return;
  r = r * 175 / 100; if (r > w / 2) r = w / 2; if (r > h / 2) r = h / 2;
  int ri = max(0, r - t);
  const uint8_t* to = r >= 2 ? corner(r) : nullptr; const uint8_t* ti = ri >= 2 ? corner(ri) : nullptr;
  int iw = w - 2 * t, ih = h - 2 * t;
  for (int row = 0; row < h; row++) {
    int yy = y + row; if (yy < cy0 || yy > cy1) continue;
    bool bandRow = row < t || row >= h - t;
    for (int col_ = 0; col_ < w; col_++) {
      bool edgeCol = col_ < t || col_ >= w - t;
      if (!bandRow && !edgeCol && !(row < r || row >= h - r) ) { col_ = w - t - 1; continue; }       // skip the empty middle quickly
      int ao = cover(to, r, w, h, col_, row), ai = cover(ti, ri, iw, ih, col_ - t, row - t);
      int a = ao * (255 - ai) / 255; if (alpha != 255) a = a * alpha / 255;
      bpx(x + col_, yy, c, a);
    }
  }
}
void maskBlit(const uint8_t* m, int mw, int mh, int x, int y, int w, int h, uint16_t c, uint8_t alpha) {
  if (w <= 0 || h <= 0) return;
  float fx = (float)mw / w, fy = (float)mh / h;
  for (int dy = 0; dy < h; dy++) {
    int yy = y + dy; if (yy < cy0 || yy > cy1) continue;
    float y0 = dy * fy, y1 = y0 + fy; int iy0 = (int)y0, iy1 = (int)ceilf(y1); if (iy1 > mh) iy1 = mh;
    for (int dx = 0; dx < w; dx++) {
      float x0 = dx * fx, x1 = x0 + fx; int ix0 = (int)x0, ix1 = (int)ceilf(x1); if (ix1 > mw) ix1 = mw;
      float acc = 0, wsum = 0;
      for (int j = iy0; j < iy1; j++) {
        float wy = (j + 1 < y1 ? j + 1 : y1) - (j > y0 ? j : y0);
        for (int i = ix0; i < ix1; i++) { float wx = (i + 1 < x1 ? i + 1 : x1) - (i > x0 ? i : x0); float ww = wx * wy; acc += m[j * mw + i] * ww; wsum += ww; }
      }
      int a = wsum > 0 ? (int)(acc / wsum + 0.5f) : 0; if (alpha != 255) a = a * alpha / 255;
      if (a > 3) bpx(x + dx, yy, c, a > 255 ? 255 : a);
    }
  }
}
void shadow(int x, int y, int w, int h, int r, int spread, uint8_t strength) {
  for (int k = spread; k >= 1; k--) {
    uint8_t a = (uint8_t)(strength * (spread - k + 1) / (spread * spread) / 1); a = a > 40 ? 40 : a;
    squircle(x - k, y - k + spread / 2, w + 2 * k, h + 2 * k, r + k, col::BLACK, a);
  }
}

// ------------------------------------------------------------------ circles, lines, arcs, triangles
void disc(int cx, int cy, float r, uint16_t c, uint8_t a) {
  int x0 = (int)floorf(cx - r - 1), x1 = (int)ceilf(cx + r + 1), y0 = (int)floorf(cy - r - 1), y1 = (int)ceilf(cy + r + 1);
  for (int y = y0; y <= y1; y++) {
    if (y < cy0 || y > cy1) continue;
    float dy = y - cy;
    for (int x = x0; x <= x1; x++) {
      float dx = x - cx, d = sqrtf(dx * dx + dy * dy);
      float cv = r + 0.5f - d; if (cv <= 0) continue; if (cv > 1) cv = 1;
      bpx(x, y, c, (uint8_t)(cv * a));
    }
  }
}
void ring(int cx, int cy, float ro, float ri, uint16_t c, uint8_t a) {
  int x0 = (int)floorf(cx - ro - 1), x1 = (int)ceilf(cx + ro + 1), y0 = (int)floorf(cy - ro - 1), y1 = (int)ceilf(cy + ro + 1);
  for (int y = y0; y <= y1; y++) {
    if (y < cy0 || y > cy1) continue;
    float dy = y - cy;
    for (int x = x0; x <= x1; x++) {
      float dx = x - cx, d = sqrtf(dx * dx + dy * dy);
      float co = ro + 0.5f - d, ci = d - ri + 0.5f; if (co <= 0 || ci <= 0) continue;
      float cv = min(1.0f, min(co, ci)); bpx(x, y, c, (uint8_t)(cv * a));
    }
  }
}
void arc(int cx, int cy, float ro, float ri, float deg0, float deg1, uint16_t c, uint8_t a) {
  while (deg1 < deg0) deg1 += 360;
  int x0 = (int)floorf(cx - ro - 1), x1 = (int)ceilf(cx + ro + 1), y0 = (int)floorf(cy - ro - 1), y1 = (int)ceilf(cy + ro + 1);
  float mid = (ro + ri) * 0.5f, halfw = (ro - ri) * 0.5f;
  for (int y = y0; y <= y1; y++) {
    if (y < cy0 || y > cy1) continue;
    float dy = y - cy;
    for (int x = x0; x <= x1; x++) {
      float dx = x - cx, d = sqrtf(dx * dx + dy * dy);
      float cv = halfw + 0.5f - fabsf(d - mid); if (cv <= 0) continue; if (cv > 1) cv = 1;
      float ang = atan2f(dy, dx) * 57.29578f; if (ang < deg0) ang += 360; if (ang < deg0) ang += 360;
      if (ang > deg1) { ang -= 360; if (ang < deg0 || ang > deg1) continue; }
      bpx(x, y, c, (uint8_t)(cv * a));
    }
  }
  // round caps
  float a0 = deg0 * 0.0174533f, a1 = deg1 * 0.0174533f;
  if (deg1 - deg0 < 359) { disc(cx + mid * cosf(a0) + 0.5f, cy + mid * sinf(a0) + 0.5f, halfw, c, a); disc(cx + mid * cosf(a1) + 0.5f, cy + mid * sinf(a1) + 0.5f, halfw, c, a); }
}
void line(float x0, float y0, float x1, float y1, float w, uint16_t c, uint8_t a) {
  float hw = w * 0.5f;
  int bx0 = (int)floorf(min(x0, x1) - hw - 1), bx1 = (int)ceilf(max(x0, x1) + hw + 1), by0 = (int)floorf(min(y0, y1) - hw - 1), by1 = (int)ceilf(max(y0, y1) + hw + 1);
  float vx = x1 - x0, vy = y1 - y0, L2 = vx * vx + vy * vy;
  for (int y = by0; y <= by1; y++) {
    if (y < cy0 || y > cy1) continue;
    for (int x = bx0; x <= bx1; x++) {
      float px_ = x, py_ = y, t = L2 > 0 ? ((px_ - x0) * vx + (py_ - y0) * vy) / L2 : 0; t = t < 0 ? 0 : t > 1 ? 1 : t;
      float dx = px_ - (x0 + t * vx), dy = py_ - (y0 + t * vy), d = sqrtf(dx * dx + dy * dy);
      float cv = hw + 0.5f - d; if (cv <= 0) continue; if (cv > 1) cv = 1;
      bpx(x, y, c, (uint8_t)(cv * a));
    }
  }
}
void tri(float x0, float y0, float x1, float y1, float x2, float y2, uint16_t c, uint8_t a) {
  int bx0 = (int)floorf(min(x0, min(x1, x2)) - 1), bx1 = (int)ceilf(max(x0, max(x1, x2)) + 1);
  int by0 = (int)floorf(min(y0, min(y1, y2)) - 1), by1 = (int)ceilf(max(y0, max(y1, y2)) + 1);
  float ex[3] = {x1 - x0, x2 - x1, x0 - x2}, ey[3] = {y1 - y0, y2 - y1, y0 - y2}, ox[3] = {x0, x1, x2}, oy[3] = {y0, y1, y2};
  float area = ex[0] * (y2 - y0) - ey[0] * (x2 - x0); float sgn = area >= 0 ? 1.0f : -1.0f;
  float len[3]; for (int i = 0; i < 3; i++) { len[i] = sqrtf(ex[i] * ex[i] + ey[i] * ey[i]); if (len[i] < 1e-3f) len[i] = 1e-3f; }
  for (int y = by0; y <= by1; y++) {
    if (y < cy0 || y > cy1) continue;
    for (int x = bx0; x <= bx1; x++) {
      float m = 1e9f;
      for (int i = 0; i < 3; i++) { float d = sgn * (ex[i] * (y - oy[i]) - ey[i] * (x - ox[i])) / len[i]; if (d < m) m = d; }
      float cv = m + 0.5f; if (cv <= 0) continue; if (cv > 1) cv = 1;
      bpx(x, y, c, (uint8_t)(cv * a));
    }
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

// iOS-style push: the new screen slides in from the right while the old one drifts left at 1/3 speed.
// push=false is the reverse (pop).  `snap` = the old/leaving screen, framebuffer = the new/revealed screen.
void transitionSlide(const uint16_t* snap, bool push, int y0, int h, int steps) {
  if (!snap || !px) return;
  for (int i = 1; i <= steps; i++) {
    float t = (float)i / steps; t = 1 - (1 - t) * (1 - t) * (1 - t);        // ease-out cubic
    int o = (int)(t * SCR_W); if (i == steps) o = SCR_W;
    if (push) {                       // snap = under (old), px = over (new)
      int sh = o / 3;                 // parallax of the old screen
      pushStrip(snap, sh, 0, SCR_W - o, y0, h);
      pushStrip(px, 0, SCR_W - o, o, y0, h);
    } else {                          // snap = over (leaving), px = under (revealed)
      int sh = (SCR_W - o) / 3;
      pushStrip(px, sh, 0, o, y0, h);       // revealed part, still parallax-shifted
      pushStrip(snap, 0, o, SCR_W - o, y0, h);
    }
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
