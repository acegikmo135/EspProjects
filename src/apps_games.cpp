#include "apps.h"
#include <Preferences.h>

namespace apps {
using gfx::fb;

static uint32_t hiScore(const char* key) { Preferences p; p.begin("games", true); uint32_t v = p.getUInt(key, 0); p.end(); return v; }
static void saveHi(const char* key, uint32_t v) { Preferences p; p.begin("games", false); p.putUInt(key, v); p.end(); }

// =================================================================== Snake
class Snake : public ui::Screen {
  static constexpr int N = 18, CELL = 12, OX = 12, OY = ui::CY + 54;
  uint8_t sx[N * N], sy[N * N]; int len, dir, nextDir, fx, fy, score; bool dead, started; uint32_t acc, stepMs, best;
  int swx, swy;
  void reset() { len = 3; for (int i = 0; i < len; i++) { sx[i] = 9 - i; sy[i] = 9; } dir = nextDir = 1; score = 0; dead = false; started = false; acc = 0; stepMs = 160; food(); }
  void food() { for (;;) { fx = esp_random() % N; fy = esp_random() % N; bool ok = true; for (int i = 0; i < len; i++) if (sx[i] == fx && sy[i] == fy) ok = false; if (ok) return; } }
  void step() {
    dir = nextDir; int nx = sx[0] + (dir == 1) - (dir == 3), ny = sy[0] + (dir == 2) - (dir == 0);
    if (nx < 0 || ny < 0 || nx >= N || ny >= N) { die(); return; }
    for (int i = 0; i < len - 1; i++) if (sx[i] == nx && sy[i] == ny) { die(); return; }
    bool eat = (nx == fx && ny == fy);
    if (eat && len < N * N) len++;
    for (int i = len - 1; i > 0; i--) { sx[i] = sx[i - 1]; sy[i] = sy[i - 1]; }
    sx[0] = nx; sy[0] = ny;
    if (eat) { score++; if (stepMs > 70) stepMs -= 4; food(); }
  }
  void die() { dead = true; if ((uint32_t)score > best) { best = score; saveHi("snake", best); } }
 public:
  Snake() { fps = 30; keepAwake = true; best = hiScore("snake"); reset(); }
  void draw() override {
    gfx::text(14, ui::CY + 26, "Score " + String(score), F_BIG, col::TEXT, 0); gfx::text(SCR_W - 14, ui::CY + 28, "Best " + String(best), F_SMALL, col::TEXT2, 2);
    gfx::squircle(OX, OY, N * CELL, N * CELL, 16, col::SURFACE);
    for (int i = 0; i < len; i++) gfx::squircle(OX + sx[i] * CELL + 1, OY + sy[i] * CELL + 1, CELL - 2, CELL - 2, 4, i == 0 ? col::GOOD : gfx::darken(col::GOOD, 0.25f));
    gfx::disc(OX + fx * CELL + CELL / 2, OY + fy * CELL + CELL / 2, CELL / 2 - 1.2f, col::BAD);
    if (!started || dead) {
      gfx::shadow(OX + 24, OY + 74, 168, 64, 18, 10, 90);
      gfx::squircle(OX + 24, OY + 74, 168, 64, 18, col::SURF2);
      gfx::text(120, OY + 96, dead ? "Game over" : "Swipe to start", F_SEMI, col::TEXT, 1); gfx::text(120, OY + 118, dead ? "Tap to play again" : "Swipe to steer", F_TINY, col::TEXT2, 1);
    }
  }
  void onTouch(const TouchEvt& e) override {
    if (e.ph == TouchEvt::DOWN) { swx = e.x; swy = e.y; }
    else if (e.ph == TouchEvt::MOVE) {
      int dx = e.x - swx, dy = e.y - swy;
      if (abs(dx) > 14 || abs(dy) > 14) {
        int d = abs(dx) > abs(dy) ? (dx > 0 ? 1 : 3) : (dy > 0 ? 2 : 0);
        if (d != (dir + 2) % 4) nextDir = d;
        if (!dead) started = true;
        swx = e.x; swy = e.y;
      }
    } else if (e.ph == TouchEvt::UP && e.isTap() && dead) reset();
  }
  void onTick(uint32_t dt) override { if (started && !dead) { acc += dt; while (acc >= stepMs && !dead) { acc -= stepMs; step(); } } }
};
ui::Screen* makeSnake() { return new Snake(); }

// =================================================================== 2048
class Game2048 : public ui::Screen {
  int b[4][4]; uint32_t score = 0, best; bool over = false;
  static constexpr int OY = ui::CY + 54;
  void spawn() { int free = 0; for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) if (!b[r][c]) free++; if (!free) return; int k = esp_random() % free;
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) if (!b[r][c] && k-- == 0) { b[r][c] = (esp_random() % 10) ? 2 : 4; return; } }
  void reset() { memset(b, 0, sizeof b); score = 0; over = false; spawn(); spawn(); }
  bool slide(int dir) {   // 0 up 1 right 2 down 3 left
    bool moved = false;
    for (int i = 0; i < 4; i++) {
      int line[4], n = 0;
      for (int j = 0; j < 4; j++) { int r = dir == 0 ? j : dir == 2 ? 3 - j : i, c = dir == 3 ? j : dir == 1 ? 3 - j : i; if (b[r][c]) line[n++] = b[r][c]; }
      int out[4] = {0}, m = 0;
      for (int j = 0; j < n; j++) { if (j + 1 < n && line[j] == line[j + 1]) { out[m++] = line[j] * 2; score += line[j] * 2; j++; } else out[m++] = line[j]; }
      for (int j = 0; j < 4; j++) { int r = dir == 0 ? j : dir == 2 ? 3 - j : i, c = dir == 3 ? j : dir == 1 ? 3 - j : i; if (b[r][c] != out[j]) moved = true; b[r][c] = out[j]; }
    }
    return moved;
  }
  bool canMove() { for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) { if (!b[r][c]) return true; if (c < 3 && b[r][c] == b[r][c + 1]) return true; if (r < 3 && b[r][c] == b[r + 1][c]) return true; } return false; }
  static uint16_t tileCol(int v) { switch (v) { case 2: return RGB(238, 228, 218); case 4: return RGB(237, 224, 200); case 8: return RGB(242, 177, 121); case 16: return RGB(245, 149, 99); case 32: return RGB(246, 124, 95);
    case 64: return RGB(246, 94, 59); case 128: return RGB(237, 207, 114); case 256: return RGB(237, 204, 97); case 512: return RGB(237, 200, 80); case 1024: return RGB(237, 197, 63); default: return RGB(237, 194, 46); } }
 public:
  Game2048() { best = hiScore("g2048"); reset(); }
  void draw() override {
    ui::card(12, ui::CY + 6, 96, 40); gfx::text(60, ui::CY + 18, "SCORE", F_TINY, col::TEXT2, 1); gfx::text(60, ui::CY + 35, String(score), F_SEMI, col::TEXT, 1);
    ui::card(116, ui::CY + 6, 66, 40); gfx::text(149, ui::CY + 18, "BEST", F_TINY, col::TEXT2, 1); gfx::text(149, ui::CY + 35, String(best), F_SEMI, col::TEXT, 1);
    ui::button(190, ui::CY + 6, 38, 40, "New", col::ACCENT, col::WHITE, F_SMALL);
    uint16_t boardC = gfx::isDark() ? col::SURFACE : RGB(200, 200, 206), cellC = gfx::isDark() ? col::SURF2 : RGB(222, 222, 228);
    gfx::squircle(12, OY, 216, 216, 14, boardC);
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) {
      int x = 16 + c * 53, y = OY + 4 + r * 53, v = b[r][c];
      gfx::squircle(x, y, 49, 49, 9, v ? tileCol(v) : cellC);
      if (v) gfx::text(x + 24, y + 25, String(v), v < 100 ? F_BIG : v < 1000 ? F_MED : F_SMALL, v <= 4 ? RGB(80, 70, 60) : col::WHITE, 1);
    }
    if (over) { gfx::shadow(30, OY + 78, 180, 60, 18, 10, 90); gfx::squircle(30, OY + 78, 180, 60, 18, col::SURF2); gfx::text(120, OY + 98, "No more moves", F_SEMI, col::TEXT, 1); gfx::text(120, OY + 120, "Tap New to retry", F_TINY, col::TEXT2, 1); }
  }
  void onTouch(const TouchEvt& e) override {
    if (e.ph != TouchEvt::UP) return;
    if (e.isTap() && hit(e.x, e.y, 190, ui::CY + 6, 38, 40)) { reset(); return; }
    int dx = e.dx(), dy = e.dy(); if (over || (abs(dx) < 24 && abs(dy) < 24)) return;
    int d = abs(dx) > abs(dy) ? (dx > 0 ? 1 : 3) : (dy > 0 ? 2 : 0);
    if (slide(d)) { spawn(); if (score > best) { best = score; saveHi("g2048", best); } if (!canMove()) over = true; }
  }
};
ui::Screen* make2048() { return new Game2048(); }
}  // namespace apps
