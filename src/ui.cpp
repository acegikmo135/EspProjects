#include "ui.h"
#include "led.h"
#include "net.h"
#include "settings.h"
#include "storage.h"
#include "phone.h"
#include "config.h"

namespace ui {
std::function<void()> onRecents;

static std::vector<Screen*> stk;
static std::vector<Screen*> graveyard;
static std::vector<Notif> nots;
static uint16_t* snap = nullptr;
static bool redraw = true, locked_ = false;
static uint32_t lastDraw = 0, lastTick = 0, lastSig = 0, lastPump = 0;
static String sigStr;

// shade
constexpr int SHADE_H = 276;
static int shadeY = 0, shadeTarget = 0, shadeStartY = 0, shadeBase = 0;
static bool shadeDrag = false;

// toast
static String toastMsg; static uint32_t toastUntil = 0;

// busy modal
static bool busyOn = false, busyCancellable = true, busyCancelled = false; static String busyTitle, busyText; static int busyPct = -1;

enum Zone { Z_NONE, Z_APP, Z_NAV, Z_PULL, Z_SHADE, Z_LOCK, Z_BUSY, Z_BACKBTN };
static Zone zone = Z_NONE; static int lockStartY = 0;

std::vector<Notif>& notifs() { return nots; }
void invalidate() { redraw = true; }
Screen* top() { return stk.empty() ? nullptr : stk.back(); }
int depth() { return stk.size(); }
bool locked() { return locked_; }

// ------------------------------------------------------------------ helpers
static bool barBack = false;            // set by appBar() each frame: the visible nav bar has a back button
static int  navPressX = -1;

static inline uint16_t panelCol() { return gfx::isDark() ? RGB(44, 44, 46) : RGB(255, 255, 255); }

void bg(uint16_t c) { gfx::fill(0, CY, SCR_W, CH, c); }
void card(int x, int y, int w, int h, uint16_t c) { gfx::squircle(x, y, w, h, 12, c); }

void appBar(const String& title, int actionIcon, bool active, bool line) {
  gfx::fill(0, CY, SCR_W, BAR_H, col::BAR);
  if (line) gfx::fill(0, CY + BAR_H - 1, SCR_W, 1, col::SEP);
  int cy = CY + BAR_H / 2;
  barBack = depth() > 1;
  if (barBack) gfx::icon(IC_BACK, 18, cy, 32, col::ACCENT);
  gfx::text(SCR_W / 2, cy, gfx::fit(title, 150, F_MED), F_MED, col::TEXT, 1);
  if (actionIcon) gfx::icon(actionIcon, SCR_W - 24, cy, 22, active ? col::ACCENT : col::TEXT2);
}
bool inActionBtn(int x, int y) { return x > SCR_W - 48 && y >= CY && y < CY + BAR_H; }

void sw(int x, int y, bool on) {          // 46 x 28 iOS switch
  uint16_t off = gfx::isDark() ? RGB(57, 57, 61) : RGB(222, 222, 226);
  gfx::squircle(x, y, 46, 28, 14, on ? col::GOOD : off);
  int kx = on ? x + 46 - 14 : x + 14, ky = y + 14;
  gfx::disc(kx, ky + 1, 12, RGB(0, 0, 0), 70);
  gfx::disc(kx, ky, 12, 0xFFFF);
}
void button(int x, int y, int w, int h, const String& label, uint16_t c, uint16_t tc, FontId f) {
  gfx::squircle(x, y, w, h, min(14, h / 2), c);
  gfx::textBox(x, y, w, h, label, f, tc, 1);
}
void progress(int x, int y, int w, int h, int pct, uint16_t c) {
  gfx::squircle(x, y, w, h, h / 2, col::SURF2);
  if (pct < 0) {                          // indeterminate: bouncing block
    int bw = w / 4, t = (millis() / 6) % (2 * (w - bw)); int o = t < (w - bw) ? t : 2 * (w - bw) - t;
    gfx::squircle(x + o, y, bw, h, h / 2, c);
  } else { if (pct > 100) pct = 100; int pw = w * pct / 100; if (pw >= h) gfx::squircle(x, y, pw, h, h / 2, c); else if (pw > 0) gfx::squircle(x, y, max(pw, 2), h, 1, c); }
}
void appIcon(int cx, int cy, int r, int icon, uint16_t color, const String& glyph, uint16_t) {
  int s = 2 * r;
  gfx::squircleG(cx - r, cy - r, s, s, (int)(s * 0.28f), gfx::lighten(color, 0.14f), gfx::darken(color, 0.08f));
  if (icon != IC_NONE) gfx::icon(icon, cx, cy, (int)(s * 0.54f), col::WHITE, color);
  else if (glyph.length()) gfx::text(cx, cy + 1, glyph.substring(0, 1), s >= 40 ? F_BIG : F_MED, col::WHITE, 1);
}

// ------------------------------------------------------------------ status + nav bars
static int wifiLevel() { if (!net::connected()) return 0; int r = net::rssi(); return r > -55 ? 3 : r > -70 ? 2 : r > -85 ? 1 : 0; }

static void drawStatus(bool wall, uint16_t fg) {
  if (!wall) gfx::fill(0, 0, SCR_W, SB_H, col::BAR);
  String t = net::clockStr();
  gfx::text(12, 10, t, F_SEMI, fg, 0);
  int x = gfx::textW(t, F_SEMI) + 22;
  if (!nots.empty()) { gfx::icon(IC_BELL, x, 10, 12, col::ACCENT); gfx::text(x + 9, 10, String(nots.size()), F_TINY, col::ACCENT, 0); }
  int r = SCR_W - 10;
  if (net::wifiOn()) {                                   // wifi fan
    int lv = wifiLevel(), cx = r - 8, cy = 14;
    for (int k = 0; k < 3; k++) { float rr = 3.4f + k * 3.2f; gfx::arc(cx, cy, rr + 0.9f, rr - 0.9f, 230, 310, fg, k < lv ? 255 : 70); }
    gfx::disc(cx, cy, 1.4f, fg, lv >= 0 ? 255 : 70);
    r -= 22;
  }
  if (phone::enabled()) { gfx::icon(IC_BT, r - 4, 10, 12, phone::connected() ? col::ACCENT : fg); r -= 15; }
  if (!storage::ready()) { gfx::icon(IC_SD, r - 4, 10, 11, col::BAD); r -= 14; }
}

static void drawNav(bool wall, uint16_t fg, bool home) {
  int y0 = SCR_H - NAV_H, cy = y0 + NAV_H / 2 + 1;
  if (!wall) gfx::fill(0, y0, SCR_W, NAV_H, col::BAR);
  if (!home) {
    if (navPressX == 0) gfx::disc(30, cy, 12, fg, 40);
    if (navPressX == 2) gfx::disc(210, cy, 12, fg, 40);
    gfx::icon(IC_BACK, 30, cy, 26, wall ? fg : col::TEXT2);
    gfx::icon(IC_RECENT, 210, cy, 14, wall ? fg : col::TEXT2);
  }
  gfx::squircle(SCR_W / 2 - 46, y0 + NAV_H - 10, 92, 5, 2, fg, navPressX == 1 ? 255 : 190);
}

// ------------------------------------------------------------------ toast, banner + busy
static String banApp, banTitle, banBody; static uint32_t banAt = 0, banUntil = 0;
void toast(const String& s, uint32_t ms) { toastMsg = s; toastUntil = millis() + ms; redraw = true; }
static void drawToast() {
  if (millis() > toastUntil || !toastMsg.length()) return;
  String m = gfx::fit(toastMsg, 196, F_SMALL); int w = gfx::textW(m, F_SMALL) + 32, x = (SCR_W - w) / 2, y = SCR_H - NAV_H - 44;
  gfx::shadow(x, y, w, 34, 17, 6);
  gfx::squircle(x, y, w, 34, 17, gfx::isDark() ? RGB(70, 70, 74) : RGB(60, 60, 64), 245);
  gfx::text(SCR_W / 2, y + 17, m, F_SMALL, col::WHITE, 1);
}
static void drawBanner() {
  uint32_t n = millis(); if (!banUntil || n > banUntil || shadeY > 0 || locked_) return;
  float t = min(1.0f, (n - banAt) / 220.0f); t = 1 - (1 - t) * (1 - t) * (1 - t);
  float out = n > banUntil - 220 ? (n - (banUntil - 220)) / 220.0f : 0;
  int y = SB_H + 2 - (int)((1 - t + out) * 64);
  gfx::shadow(8, y, 224, 54, 16, 7);
  gfx::squircle(8, y, 224, 54, 16, panelCol(), 255);
  gfx::squircleG(18, y + 12, 30, 30, 7, gfx::lighten(col::ACCENT, 0.2f), col::ACCENT);
  gfx::icon(IC_BELL, 33, y + 27, 16, col::WHITE, col::ACCENT);
  gfx::text(58, y + 18, gfx::fit(banTitle.length() ? banTitle : banApp, 164, F_SEMI), F_SEMI, col::TEXT, 0);
  gfx::text(58, y + 38, gfx::fit(banBody.length() ? banBody : banApp, 164, F_SMALL), F_SMALL, col::TEXT2, 0);
}
void busyBegin(const String& t, bool c) { busyOn = true; busyTitle = t; busyText = ""; busyPct = -1; busyCancellable = c; busyCancelled = false; pump(); }
void busyEnd() { busyOn = false; redraw = true; }
bool busyUpdate(const String& t, int pct) { busyText = t; busyPct = pct; lastPump = 0; pump(); return !busyCancelled; }
static void drawBusy() {
  gfx::dim(CY, CH);
  int x = 26, y = 84, w = 188, h = busyCancellable ? 132 : 98;
  gfx::shadow(x, y, w, h, 16, 10);
  gfx::squircle(x, y, w, h, 16, panelCol());
  gfx::text(SCR_W / 2, y + 24, gfx::fit(busyTitle, 164, F_MED), F_MED, col::TEXT, 1);
  gfx::text(SCR_W / 2, y + 48, gfx::fit(busyText, 164, F_SMALL), F_SMALL, col::TEXT2, 1);
  progress(x + 20, y + 66, w - 40, 5, busyPct);
  if (busyCancellable) { gfx::fill(x, y + 88, w, 1, col::SEP); gfx::text(SCR_W / 2, y + 110, "Cancel", F_MED, col::ACCENT, 1); }
}

// ------------------------------------------------------------------ notifications / control centre
void notify(const String& app, const String& title, const String& body) {
  nots.insert(nots.begin(), {app, title, body, millis()});
  if (nots.size() > 20) nots.pop_back();
  banApp = app; banTitle = title; banBody = body; banAt = millis(); banUntil = banAt + 3600; redraw = true;
  led::flash(255, 120, 0, 600);
}

struct Tile { const char* label; int icon; uint16_t hue; std::function<bool()> state; std::function<void()> act; };
static std::vector<Tile>& tiles() {
  static std::vector<Tile> t = {
    {"Wi-Fi", IC_WIFI, RGB(10, 132, 255), [] { return net::wifiOn(); }, [] { net::setWifi(!net::wifiOn()); }},
    {"Bluetooth", IC_BT, RGB(10, 132, 255), [] { return phone::enabled(); }, [] { phone::setEnabled(!phone::enabled()); }},
    {"Web files", IC_WEB, RGB(48, 176, 199), [] { return cfg.webOn; }, [] { cfg.webOn = !cfg.webOn; cfg.save(); if (!cfg.webOn) net::webStop(); else if (!net::connected()) toast("Connect to Wi-Fi first"); }},
    {"Dark mode", IC_MOON, RGB(94, 92, 230), [] { return gfx::isDark(); }, [] { cfg.dark = !cfg.dark; cfg.save(); gfx::setTheme(cfg.dark); }},
    {"SD card", IC_SD, RGB(48, 209, 88), [] { return storage::ready(); }, [] { toast(storage::begin() ? "SD mounted" : storage::stateText()); }},
    {"Lock", IC_LOCK, RGB(255, 159, 10), [] { return false; }, [] { shadeTarget = 0; shadeY = 0; lock(); }},
  };
  return t;
}
static void tileRect(int i, int& x, int& y, int& w, int& h, int oy) { x = 8 + (i % 3) * 77; y = SB_H + oy + 10 + (i / 3) * 72; w = 71; h = 66; }

static void drawShade() {
  int oy = shadeY - SHADE_H;
  gfx::fill(0, SB_H + oy, SCR_W, SHADE_H, col::BG);
  gfx::fill(0, SB_H + oy + SHADE_H - 1, SCR_W, 1, col::SEP);
  auto& T = tiles();
  for (size_t i = 0; i < T.size(); i++) {
    int x, y, w, h; tileRect(i, x, y, w, h, oy); bool on = T[i].state();
    gfx::squircle(x, y, w, h, 18, col::SURFACE);
    gfx::disc(x + w / 2, y + 26, 19, on ? T[i].hue : col::SURF2);
    gfx::icon(T[i].icon, x + w / 2, y + 26, 22, on ? col::WHITE : col::TEXT2, on ? T[i].hue : col::SURF2);
    gfx::text(x + w / 2, y + 54, T[i].label, F_TINY, col::TEXT, 1);
  }
  int ny = SB_H + oy + 160;
  gfx::text(16, ny, "Notifications", F_SEMI, col::TEXT, 0);
  if (!nots.empty()) gfx::text(SCR_W - 16, ny, "Clear", F_SMALL, col::ACCENT, 2);
  if (nots.empty()) gfx::text(SCR_W / 2, ny + 38, "No notifications", F_SMALL, col::TEXT2, 1);
  for (size_t i = 0; i < nots.size() && i < 2; i++) {
    int y = ny + 14 + i * 42;
    gfx::squircle(8, y, 224, 38, 12, col::SURFACE);
    gfx::squircleG(15, y + 8, 22, 22, 5, gfx::lighten(col::ACCENT, 0.2f), col::ACCENT);
    gfx::icon(IC_BELL, 26, y + 19, 12, col::WHITE, col::ACCENT);
    gfx::text(46, y + 12, gfx::fit(nots[i].app.length() ? nots[i].app + " - " + nots[i].title : nots[i].title, 178, F_SEMI), F_SEMI, col::TEXT, 0);
    gfx::text(46, y + 28, gfx::fit(nots[i].body, 178, F_TINY), F_TINY, col::TEXT2, 0);
  }
  gfx::squircle(SCR_W / 2 - 20, SB_H + oy + SHADE_H - 11, 40, 5, 2, col::TEXT2);
}

static void shadeTouch(const TouchEvt& e) {
  int oy = shadeY - SHADE_H;
  if (e.ph == TouchEvt::DOWN) { shadeStartY = e.y; shadeBase = shadeY; shadeDrag = true; }
  else if (e.ph == TouchEvt::MOVE && shadeDrag && e.moved) {
    shadeY = constrain(shadeBase + (e.y - shadeStartY), 0, SHADE_H); shadeTarget = shadeY; redraw = true;
  } else if (e.ph == TouchEvt::UP) {
    shadeDrag = false;
    if (e.isTap() && shadeY >= SHADE_H - 2) {
      auto& T = tiles();
      for (size_t i = 0; i < T.size(); i++) { int x, y, w, h; tileRect(i, x, y, w, h, oy); if (hit(e.x, e.y, x, y, w, h)) { T[i].act(); redraw = true; return; } }
      int ny = SB_H + oy + 160;
      if (!nots.empty() && hit(e.x, e.y, SCR_W - 80, ny - 14, 80, 28)) { nots.clear(); redraw = true; return; }
      for (size_t i = 0; i < nots.size() && i < 2; i++) { int y = ny + 14 + i * 42; if (hit(e.x, e.y, 8, y, 224, 38)) { nots.erase(nots.begin() + i); redraw = true; return; } }
      if (e.y > SB_H + SHADE_H - 24) { shadeTarget = 0; }
    } else shadeTarget = shadeY > SHADE_H / 3 ? SHADE_H : 0;
    redraw = true;
  }
}

// ------------------------------------------------------------------ lock screen
void lock() { locked_ = true; zone = Z_NONE; redraw = true; }
void unlock() { locked_ = false; input::poke(); redraw = true; }
static void drawLock() {
  gfx::drawWallpaper(0, SCR_H);
  uint16_t fg = gfx::isDark() ? col::WHITE : RGB(20, 20, 24);
  gfx::icon(IC_LOCK, SCR_W / 2, 30, 14, fg);
  gfx::text(SCR_W / 2, 56, net::dateStr(), F_MED, fg, 1);
  gfx::text(SCR_W / 2, 112, net::clockStr(), F_CLOCK, fg, 1);
  int y = 172;
  for (size_t i = 0; i < nots.size() && i < 3; i++, y += 48) {
    gfx::squircle(10, y, 220, 42, 14, gfx::isDark() ? RGB(30, 30, 34) : col::WHITE, 150);
    gfx::squircleG(17, y + 9, 24, 24, 6, gfx::lighten(col::ACCENT, 0.2f), col::ACCENT);
    gfx::icon(IC_BELL, 29, y + 21, 13, col::WHITE, col::ACCENT);
    gfx::text(50, y + 14, gfx::fit(nots[i].title, 172, F_SEMI), F_SEMI, fg, 0);
    gfx::text(50, y + 31, gfx::fit(nots[i].body, 172, F_TINY), F_TINY, fg, 0);
  }
  gfx::text(SCR_W / 2, SCR_H - 30, "Swipe up to unlock", F_SMALL, fg, 1);
  gfx::squircle(SCR_W / 2 - 46, SCR_H - 10, 92, 5, 2, fg, 200);
}

// ------------------------------------------------------------------ rendering
static void renderNoFlush() {
  if (stk.empty()) return;
  if (locked_) { drawLock(); gfx::dirtyAll(); return; }
  size_t base = stk.size() - 1; while (base > 0 && stk[base]->overlay) base--;
  bool wall = stk[base]->wallpaper();
  uint16_t fg = col::TEXT; if (wall) fg = gfx::isDark() ? col::WHITE : RGB(20, 20, 24);
  barBack = false;
  if (wall) gfx::drawWallpaper(0, SCR_H); else gfx::fill(0, 0, SCR_W, SCR_H, col::BG);
  for (size_t i = base; i < stk.size(); i++) stk[i]->draw();
  gfx::unclip();
  if (shadeY > 0) drawShade();
  drawStatus(wall, fg); drawNav(wall, fg, wall && stk.size() == 1);
  if (busyOn) drawBusy();
  drawBanner();
  drawToast();
  gfx::dirtyAll();
}
static void render() { renderNoFlush(); gfx::flush(); lastDraw = millis(); redraw = false; }

// ------------------------------------------------------------------ navigation
static bool animOK() { return cfg.anim && snap && gfx::px; }

void push(Screen* s) {
  bool slide = animOK() && !stk.empty() && !s->overlay && !locked_;
  if (slide) gfx::snapshot(snap);
  stk.push_back(s); s->onEnter();
  if (slide) { renderNoFlush(); gfx::transitionSlide(snap, true, 0, SCR_H, 7); gfx::markClean(); }
  redraw = true;
}
void pop() {
  if (stk.size() <= 1) return;
  Screen* t = stk.back(); bool slide = animOK() && !t->overlay && !locked_;
  if (slide) gfx::snapshot(snap);
  stk.pop_back(); t->onLeave(); graveyard.push_back(t);
  if (slide) { renderNoFlush(); gfx::transitionSlide(snap, false, 0, SCR_H, 7); gfx::markClean(); }
  redraw = true;
}
void replaceTop(Screen* s) {
  if (stk.size() > 1) { Screen* t = stk.back(); stk.pop_back(); t->onLeave(); graveyard.push_back(t); }
  stk.push_back(s); s->onEnter(); redraw = true;
}
void goHome() {
  while (stk.size() > 1) { Screen* t = stk.back(); stk.pop_back(); t->onLeave(); graveyard.push_back(t); }
  shadeTarget = shadeY = 0; redraw = true;
}
bool back() {
  if (busyOn) return true;
  if (shadeY > 0) { shadeTarget = 0; return true; }
  if (locked_) return true;
  if (stk.empty()) return false;
  if (stk.back()->onBack()) { redraw = true; return true; }
  if (stk.size() > 1) { pop(); return true; }
  return false;
}

void begin(Screen* home) {
  snap = gfx::allocSnap();
  stk.push_back(home); home->onEnter();
  net::idleHook = [] { pump(); };
  redraw = true;
}

// ------------------------------------------------------------------ touch routing
static void handleTouch(const TouchEvt& e) {
  if (locked_) {
    if (e.ph == TouchEvt::DOWN) lockStartY = e.y;
    else if (e.ph == TouchEvt::MOVE && e.sy - e.y > 40) { unlock(); zone = Z_NONE; }          // swipe up anywhere (unlocks as soon as it is clearly an upward swipe)
    else if (e.ph == TouchEvt::UP && (e.sy - e.y > 30 || lockStartY - e.y > 30)) { unlock(); zone = Z_NONE; }
    return;
  }
  if (busyOn) {
    if (e.ph == TouchEvt::UP && busyCancellable && hit(e.x, e.y, 26, 84 + 88, 188, 44)) busyCancelled = true;
    return;
  }
  if (e.ph == TouchEvt::DOWN) {
    bool overlayTop = !stk.empty() && stk.back()->overlay;
    if (shadeY > 0) zone = Z_SHADE;
    else if (e.y < SB_H + 4) zone = Z_PULL;
    else if (e.y >= SCR_H - NAV_H) { zone = Z_NAV; navPressX = e.x < 70 ? 0 : e.x < 170 ? 1 : 2; redraw = true; }
    else if (barBack && !overlayTop && hit(e.x, e.y, 0, CY, 76, BAR_H)) { zone = Z_BACKBTN; redraw = true; }
    else zone = Z_APP;
  }
  switch (zone) {
    case Z_PULL:
      if (e.ph == TouchEvt::DOWN) { shadeStartY = e.y; shadeBase = 0; shadeDrag = true; }
      else if (e.ph == TouchEvt::MOVE && shadeDrag) { shadeY = constrain(e.y - shadeStartY, 0, SHADE_H); shadeTarget = shadeY; redraw = true; }
      else if (e.ph == TouchEvt::UP) { shadeDrag = false; shadeTarget = shadeY > 50 ? SHADE_H : 0; redraw = true; }
      break;
    case Z_SHADE: shadeTouch(e); break;
    case Z_BACKBTN:
      if (e.ph == TouchEvt::UP) { if (hit(e.x, e.y, 0, CY, 76, BAR_H)) back(); redraw = true; }
      break;
    case Z_NAV:
      if (e.ph == TouchEvt::UP) {
        int idx = navPressX; navPressX = -1; redraw = true;
        bool swipeUp = e.sy - e.y > 28;
        if (swipeUp || (e.y >= SCR_H - NAV_H && (e.x < 70 ? 0 : e.x < 170 ? 1 : 2) == idx)) {
          if (swipeUp) { if (stk.size() > 1) goHome(); }
          else if (idx == 0) back();
          else if (idx == 1) goHome();
          else if (onRecents) { if (stk.size() > 1) goHome(); onRecents(); }
        }
      }
      break;
    case Z_APP: if (!stk.empty()) { stk.back()->onTouch(e); redraw = true; } break;
    default: break;
  }
}

void pump() {
  uint32_t n = millis();
  if (n - lastPump < 40) return;
  lastPump = n;
  TouchEvt e;
  if (input::poll(e) && busyOn) handleTouch(e);
  render();
}

void run() {
  for (auto* g : graveyard) delete g;
  graveyard.clear();
  uint32_t now = millis();
  TouchEvt e;
  if (input::poll(e)) handleTouch(e);
  BootKey k = input::bootKey();
  if (k == BK_SHORT) { if (locked_) unlock(); else lock(); }
  else if (k == BK_LONG && !locked_) goHome();

  Screen* t = top();
  if (!locked_ && cfg.lockSec && t && !t->keepAwake && !busyOn && now - input::lastActivity() > (uint32_t)cfg.lockSec * 1000) lock();

  uint32_t dt = now - lastTick; lastTick = now;
  if (!locked_ && t) t->onTick(dt);               // may call invalidate(); sample the flag afterwards
  bool need = redraw;
  if (!locked_ && t && t->fps && now - lastDraw >= 1000u / t->fps) need = true;
  if (locked_ && now - lastDraw > 1000) need = true;
  if (banUntil) { if (now > banUntil) banUntil = 0; need = true; }
  if (shadeY != shadeTarget && !shadeDrag) {
    if (cfg.anim) shadeY += (shadeTarget - shadeY) / 2 + ((shadeTarget > shadeY) ? 1 : -1) * ((abs(shadeTarget - shadeY) > 1) ? 0 : 1);
    else shadeY = shadeTarget;
    shadeY = constrain(shadeY, 0, SHADE_H); need = true;
  }
  if (toastUntil && now > toastUntil) { toastUntil = 0; toastMsg = ""; need = true; }
  if (now - lastSig > 500) {                       // status bar changes (clock, wifi, ble, sd, notifications)
    lastSig = now;
    String s = net::clockStr() + String(wifiLevel()) + net::wifiOn() + phone::enabled() + phone::connected() + storage::ready() + nots.size();
    if (s != sigStr) { sigStr = s; need = true; }
  }
  if (need) render();
}

// ------------------------------------------------------------------ ListScreen (inset grouped list)
static constexpr int LX = 12, LW = 216;      // card x / width

void ListScreen::layout() {
  pos.assign(items.size(), {0, 0}); cards.clear();
  int y = 10;
  for (size_t i = 0; i < items.size(); i++) {
    Item& it = items[i];
    if (it.kind == Item::HEADER) { int h = i == 0 ? 26 : 38; pos[i] = {y, h}; y += h; continue; }
    bool starts = i == 0 || items[i - 1].kind == Item::HEADER;
    if (starts) cards.push_back({(int)i, (int)i, y, y});
    pos[i] = {y, rowH}; y += rowH;
    cards.back().last = i; cards.back().y1 = y;
    bool ends = i + 1 == items.size() || items[i + 1].kind == Item::HEADER;
    if (ends) y += (i + 1 == items.size() ? 12 : 4);
  }
  totalH = y + 4;
  sc.maxPos = max(0.0f, (float)(totalH - BODY_H));
}
void ListScreen::refresh() {
  if (rebuild) { float p = sc.pos; items.clear(); rebuild(*this); sc.pos = p; }
  layout(); invalidate();
}
int ListScreen::rowAt(int y) {
  int cyy = y - BODY_Y + (int)sc.pos;
  for (size_t i = 0; i < items.size(); i++) if (cyy >= pos[i].y && cyy < pos[i].y + pos[i].h) return i;
  return -1;
}
static String marquee(const String& s, int maxw, FontId f, int off) {
  if (gfx::textW(s, f) <= maxw) return s;
  if (off <= 0) return gfx::fit(s, maxw, f);
  String loop = s + "     "; int n = loop.length(); String t = loop + loop; String out;
  int st = off % n;
  for (int i = st; i < (int)t.length(); i++) { String nx = out + t[i]; if (gfx::textW(nx, f) > maxw) break; out = nx; }
  return out;
}
void ListScreen::draw() {
  if (pos.size() != items.size()) layout();
  gfx::clip(BODY_Y, CY + CH - 1);
  int top0 = BODY_Y - (int)sc.pos;
  uint16_t pressCol = col::SURF2;
  for (auto& cd : cards) {
    int y0 = top0 + cd.y0, y1 = top0 + cd.y1;
    if (y1 < BODY_Y - 2 || y0 > CY + CH) continue;
    gfx::squircle(LX, y0, LW, y1 - y0, 12, col::SURFACE);
    for (int i = cd.first; i <= cd.last; i++) {
      Item& it = items[i]; int y = top0 + pos[i].y, h = pos[i].h;
      if (y + h < BODY_Y || y > CY + CH) continue;
      bool first = i == cd.first, last = i == cd.last;
      if (i == pressed && it.kind != Item::SWITCH) {
        if (first || last) { gfx::clip(max(BODY_Y, y), min(CY + CH - 1, y + h - 1)); gfx::squircle(LX, y0, LW, y1 - y0, 12, pressCol); gfx::clip(BODY_Y, CY + CH - 1); }
        else gfx::fill(LX, y, LW, h, pressCol);
      }
      int tx = LX + 14, cy = y + h / 2;
      if (it.icon != IC_NONE || it.glyph.length()) {
        gfx::squircleG(LX + 11, cy - 14, 29, 29, 7, gfx::lighten(it.iconCol, 0.18f), gfx::darken(it.iconCol, 0.06f));
        if (it.icon != IC_NONE) gfx::icon(it.icon, LX + 25, cy, 17, col::WHITE, it.iconCol);
        else gfx::text(LX + 25, cy + 1, it.glyph.substring(0, 1), F_SEMI, col::WHITE, 1);
        tx = LX + 51;
      }
      int rw = 12;
      if (it.kind == Item::SWITCH) rw = 46 + 14;
      else if (it.kind == Item::NAV) rw = 24;
      String val = it.value.length() ? gfx::fit(it.value, 96, F_SMALL) : it.value;
      if (val.length()) rw += gfx::textW(val, F_SMALL) + 8;
      int maxw = LX + LW - tx - rw;
      bool hasSub = it.sub.length() > 0;
      uint16_t tc = it.kind == Item::BUTTON ? col::ACCENT : it.titleCol;
      int mq = i == pressed ? marq : 0;
      gfx::text(tx, hasSub ? cy - 8 : cy, marquee(it.title, maxw, F_SMALL, mq), F_SMALL, tc, 0);
      if (hasSub) gfx::text(tx, cy + 10, marquee(it.sub, maxw, F_TINY, mq), F_TINY, col::TEXT2, 0);
      int rx = LX + LW - 12;
      if (it.kind == Item::SWITCH) { sw(LX + LW - 12 - 46, cy - 14, it.on); }
      else {
        if (it.kind == Item::NAV) { gfx::icon(IC_CHEV, rx - 5, cy, 22, col::TEXT2); rx -= 18; }
        if (val.length()) gfx::text(rx, cy, val, F_SMALL, col::TEXT2, 2);
      }
      if (!last) gfx::fill(tx, y + h - 1, LX + LW - tx, 1, col::SEP);
    }
  }
  for (size_t i = 0; i < items.size(); i++) if (items[i].kind == Item::HEADER) {
    int y = top0 + pos[i].y; if (y + pos[i].h < BODY_Y || y > CY + CH) continue;
    String h = items[i].title; h.toUpperCase();
    gfx::text(LX + 16, y + pos[i].h - 12, gfx::fit(h, LW - 20, F_TINY), F_TINY, col::TEXT2, 0);
  }
  if (items.empty()) gfx::text(SCR_W / 2, BODY_Y + 80, emptyText, F_SMALL, col::TEXT2, 1);
  gfx::unclip();
  appBar(title, actionIcon, true, sc.pos > 2);
}
void ListScreen::onTouch(const TouchEvt& e) {
  if (e.ph == TouchEvt::DOWN) {
    if (inActionBtn(e.x, e.y)) { pressed = -2; return; }
    sc.down(e.y); marq = 0; pressed = e.y >= BODY_Y ? rowAt(e.y) : -1; downT = millis(); longDone = false;
    if (pressed >= 0 && items[pressed].kind == Item::HEADER) pressed = -1;
  } else if (e.ph == TouchEvt::MOVE) {
    if (pressed == -2) return;
    if (e.moved) { pressed = -1; sc.move(e.y); }
  } else if (e.ph == TouchEvt::UP) {
    sc.up();
    int p = pressed; pressed = -1;
    if (p == -2) { if (inActionBtn(e.x, e.y) && onAction) onAction(); return; }
    if (e.isTap() && p >= 0 && p < (int)items.size() && !longDone) {
      Item& it = items[p];
      if (it.kind == Item::SWITCH) { it.on = !it.on; auto f = it.onSwitch; bool on = it.on; if (f) f(on); }   // copies: refresh() may destroy `it`
      else if (it.onTap) { auto f = it.onTap; f(); }
    }
  }
}
void ListScreen::onTick(uint32_t dt) {
  if (sc.update()) invalidate();
  if (ticker) ticker(dt);
  if (pressed >= 0 && pressed < (int)items.size() && millis() - downT > 350) {            // held: scroll long text (one character per 90 ms)
    int m = (int)((millis() - downT - 350) / 90) + 1;
    if (!items[pressed].onLong) longDone = true;   // holding to read must not trigger the row on release
    if (m != marq) { marq = m; invalidate(); }
  }
  if (pressed >= 0 && pressed < (int)items.size() && !longDone && items[pressed].onLong && millis() - downT > 550) {
    longDone = true;
    int p = pressed; pressed = -1; auto f = items[p].onLong; f(); invalidate();
  }
}
}  // namespace ui
