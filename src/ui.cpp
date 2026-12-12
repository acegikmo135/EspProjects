#include "ui.h"
#include "led.h"
#include "net.h"
#include "settings.h"
#include "storage.h"
#include "phone.h"
#include "config.h"

namespace ui {
using gfx::fb;
std::function<void()> onRecents;

static std::vector<Screen*> stk;
static std::vector<Screen*> graveyard;
static std::vector<Notif> nots;
static uint16_t* snap = nullptr;
static bool redraw = true, locked_ = false;
static uint32_t lastDraw = 0, lastTick = 0, lastSig = 0, lastPump = 0;
static String sigStr;

// shade
constexpr int SHADE_H = 262;
static int shadeY = 0, shadeTarget = 0, shadeStartY = 0, shadeBase = 0;
static bool shadeDrag = false;

// toast
static String toastMsg; static uint32_t toastUntil = 0;

// busy modal
static bool busyOn = false, busyCancellable = true, busyCancelled = false; static String busyTitle, busyText; static int busyPct = -1;

enum Zone { Z_NONE, Z_APP, Z_NAV, Z_PULL, Z_SHADE, Z_LOCK, Z_BUSY };
static Zone zone = Z_NONE; static int navPress = -1; static int lockStartY = 0;

std::vector<Notif>& notifs() { return nots; }
void invalidate() { redraw = true; }
Screen* top() { return stk.empty() ? nullptr : stk.back(); }
int depth() { return stk.size(); }
bool locked() { return locked_; }

// ------------------------------------------------------------------ helpers
void bg(uint16_t c) { fb.fillRect(0, CY, SCR_W, CH, c); }

void card(int x, int y, int w, int h, uint16_t c) { gfx::rrect(x, y, w, h, 8, c, col::BG); }

void appBar(const String& title, int actionIcon, bool active) {
  fb.fillRect(0, CY, SCR_W, BAR_H, col::BG);
  fb.drawFastHLine(0, CY + BAR_H - 1, SCR_W, col::SURF2);
  gfx::text(14, CY + BAR_H / 2, gfx::fit(title, actionIcon ? 170 : 212, F_MED), F_MED, col::TEXT, 0);
  if (actionIcon) gfx::icon(actionIcon, SCR_W - 22, CY + BAR_H / 2, 20, active ? col::ACCENT : col::TEXT2);
}
bool inActionBtn(int x, int y) { return x > SCR_W - 46 && y >= CY && y < CY + BAR_H; }

void sw(int x, int y, bool on) {
  gfx::rrect(x, y, 36, 20, 10, on ? col::ACCENT2 : col::SURF2, col::BG);
  gfx::circle(on ? x + 26 : x + 10, y + 10, 8, on ? col::ACCENT : col::TEXT2, on ? col::ACCENT2 : col::SURF2);
}
void button(int x, int y, int w, int h, const String& label, uint16_t c, uint16_t tc, FontId f) {
  gfx::rrect(x, y, w, h, 8, c, col::BG);
  gfx::textBox(x, y, w, h, label, f, tc, 1);
}
void progress(int x, int y, int w, int h, int pct, uint16_t c) {
  gfx::rrect(x, y, w, h, h / 2, col::SURF2, col::SURFACE);
  if (pct < 0) {                          // indeterminate: bouncing block
    int bw = w / 4, t = (millis() / 6) % (2 * (w - bw)); int o = t < (w - bw) ? t : 2 * (w - bw) - t;
    gfx::rrect(x + o, y, bw, h, h / 2, c, col::SURF2);
  } else { if (pct > 100) pct = 100; int pw = w * pct / 100; if (pw > h) gfx::rrect(x, y, pw, h, h / 2, c, col::SURF2); else if (pw > 0) fb.fillRect(x, y, pw, h, c); }
}
void appIcon(int cx, int cy, int r, int icon, uint16_t color, const String& glyph, uint16_t bgc) {
  gfx::circle(cx, cy, r, color, bgc);
  if (icon != IC_NONE) gfx::icon(icon, cx, cy, r + 4, col::WHITE, color);
  else if (glyph.length()) gfx::text(cx, cy + 1, glyph.substring(0, 1), F_MED, col::WHITE, 1);
}

// ------------------------------------------------------------------ status + nav bars
static int wifiLevel() { if (!net::connected()) return 0; int r = net::rssi(); return r > -55 ? 4 : r > -65 ? 3 : r > -75 ? 2 : r > -85 ? 1 : 0; }

static void drawStatus() {
  fb.fillRect(0, 0, SCR_W, SB_H, col::BAR);
  String t = net::clockStr();
  gfx::text(7, 10, t, F_SMALL, col::TEXT, 0);
  int x = gfx::textW(t, F_SMALL) + 16;
  if (!nots.empty()) { gfx::icon(IC_BELL, x + 5, 10, 13, col::ACCENT, col::BAR); gfx::text(x + 14, 10, String(nots.size()), F_TINY, col::ACCENT, 0); }
  int r = SCR_W - 6;
  if (net::wifiOn()) {
    int lv = wifiLevel();
    for (int i = 0; i < 4; i++) { int h = 3 + i * 2; fb.fillRect(r - 16 + i * 4, 15 - h, 3, h, i < lv ? col::TEXT : col::SURF2); }
    r -= 22;
  }
  if (phone::enabled()) { gfx::icon(IC_BT, r - 5, 10, 14, phone::connected() ? col::ACCENT : col::TEXT2, col::BAR); r -= 18; }
  gfx::icon(IC_SD, r - 5, 10, 13, storage::ready() ? col::TEXT2 : col::BAD, col::BAR); r -= 16;
}

static void drawNav() {
  int y0 = SCR_H - NAV_H, cy = y0 + NAV_H / 2;
  fb.fillRect(0, y0, SCR_W, NAV_H, col::BAR);
  const int ic[3] = {IC_BACK, IC_HOME, IC_RECENT};
  for (int i = 0; i < 3; i++) {
    int x = 40 + 80 * i;
    if (navPress == i) gfx::circle(x, cy, 11, col::SURF2, col::BAR);
    gfx::icon(ic[i], x, cy, 14, col::TEXT, navPress == i ? col::SURF2 : col::BAR);
  }
}

// ------------------------------------------------------------------ toast + busy
void toast(const String& s, uint32_t ms) { toastMsg = s; toastUntil = millis() + ms; redraw = true; }
static void drawToast() {
  if (millis() > toastUntil || !toastMsg.length()) return;
  String m = gfx::fit(toastMsg, 200, F_SMALL); int w = gfx::textW(m, F_SMALL) + 28, x = (SCR_W - w) / 2, y = SCR_H - NAV_H - 40;
  gfx::rrect(x, y, w, 30, 15, col::SURF2, col::BG);
  gfx::text(SCR_W / 2, y + 15, m, F_SMALL, col::TEXT, 1);
}
void busyBegin(const String& t, bool c) { busyOn = true; busyTitle = t; busyText = ""; busyPct = -1; busyCancellable = c; busyCancelled = false; pump(); }
void busyEnd() { busyOn = false; redraw = true; }
bool busyUpdate(const String& t, int pct) { busyText = t; busyPct = pct; lastPump = 0; pump(); return !busyCancelled; }
static void drawBusy() {
  gfx::dim(CY, CH);
  int x = 20, y = 80, w = 200, h = busyCancellable ? 120 : 96;
  gfx::rrect(x, y, w, h, 14, col::SURFACE, col::BG);
  gfx::text(SCR_W / 2, y + 20, gfx::fit(busyTitle, 176, F_MED), F_MED, col::TEXT, 1);
  gfx::text(SCR_W / 2, y + 46, gfx::fit(busyText, 176, F_SMALL), F_SMALL, col::TEXT2, 1);
  progress(x + 16, y + 62, w - 32, 8, busyPct);
  if (busyCancellable) button(x + 50, y + 80, 100, 30, "Cancel", col::SURF2, col::TEXT);
}

// ------------------------------------------------------------------ notifications / shade
void notify(const String& app, const String& title, const String& body) {
  nots.insert(nots.begin(), {app, title, body, millis()});
  if (nots.size() > 20) nots.pop_back();
  toast(title.length() ? title : body); redraw = true;
  led::flash(255, 120, 0, 600);
}

struct Tile { const char* label; int icon; std::function<bool()> state; std::function<void()> act; };
static std::vector<Tile>& tiles() {
  static std::vector<Tile> t = {
    {"Wi-Fi", IC_WIFI, [] { return net::wifiOn(); }, [] { net::setWifi(!net::wifiOn()); }},
    {"Bluetooth", IC_BT, [] { return phone::enabled(); }, [] { phone::setEnabled(!phone::enabled()); }},
    {"Web files", IC_WEB, [] { return cfg.webOn; }, [] { cfg.webOn = !cfg.webOn; cfg.save(); if (!cfg.webOn) net::webStop(); else if (!net::connected()) toast("Connect to Wi-Fi first"); }},
    {"Animations", IC_ANIM, [] { return cfg.anim; }, [] { cfg.anim = !cfg.anim; cfg.save(); }},
    {"SD card", IC_SD, [] { return storage::ready(); }, [] { toast(storage::begin() ? "SD mounted" : storage::stateText()); }},
    {"Lock", IC_LOCK, [] { return false; }, [] { shadeTarget = 0; shadeY = 0; lock(); }},
  };
  return t;
}
static void tileRect(int i, int& x, int& y, int& w, int& h, int oy) { x = 6 + (i % 3) * 78; y = SB_H + oy + 8 + (i / 3) * 58; w = 72; h = 52; }

static void drawShade() {
  int oy = shadeY - SHADE_H;
  fb.fillRect(0, SB_H + oy, SCR_W, SHADE_H, col::BG);
  fb.fillRect(0, SB_H + oy + SHADE_H - 3, SCR_W, 3, col::SURF2);
  auto& T = tiles();
  for (size_t i = 0; i < T.size(); i++) {
    int x, y, w, h; tileRect(i, x, y, w, h, oy); bool on = T[i].state();
    gfx::rrect(x, y, w, h, 12, on ? col::ACCENT2 : col::SURFACE, col::BG);
    gfx::icon(T[i].icon, x + w / 2, y + 20, 22, on ? col::WHITE : col::TEXT2, on ? col::ACCENT2 : col::SURFACE);
    gfx::text(x + w / 2, y + 42, T[i].label, F_TINY, on ? col::WHITE : col::TEXT2, 1);
  }
  int ny = SB_H + oy + 130;
  gfx::text(12, ny, "Notifications", F_SMALL, col::TEXT2, 0);
  if (!nots.empty()) gfx::text(SCR_W - 12, ny, "Clear all", F_SMALL, col::ACCENT, 2);
  if (nots.empty()) gfx::text(SCR_W / 2, ny + 50, "No notifications", F_SMALL, col::SURF2, 1);
  for (size_t i = 0; i < nots.size() && i < 3; i++) {
    int y = ny + 14 + i * 38;
    gfx::rrect(8, y, 224, 34, 8, col::SURFACE, col::BG);
    String head = nots[i].app.length() ? nots[i].app + " - " + nots[i].title : nots[i].title;
    gfx::text(16, y + 11, gfx::fit(head, 206, F_SMALL), F_SMALL, col::TEXT, 0);
    gfx::text(16, y + 25, gfx::fit(nots[i].body, 206, F_TINY), F_TINY, col::TEXT2, 0);
  }
  gfx::rrect(SCR_W / 2 - 16, SB_H + oy + SHADE_H - 12, 32, 4, 2, col::TEXT2, col::BG);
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
      int ny = SB_H + oy + 130;
      if (!nots.empty() && hit(e.x, e.y, SCR_W - 90, ny - 12, 90, 24)) { nots.clear(); redraw = true; return; }
      for (size_t i = 0; i < nots.size() && i < 3; i++) { int y = ny + 14 + i * 38; if (hit(e.x, e.y, 8, y, 224, 34)) { nots.erase(nots.begin() + i); redraw = true; return; } }
      if (e.y > SB_H + SHADE_H - 24) { shadeTarget = 0; }
    } else shadeTarget = shadeY > SHADE_H / 3 ? SHADE_H : 0;
    redraw = true;
  }
}

// ------------------------------------------------------------------ lock screen
void lock() { locked_ = true; zone = Z_NONE; redraw = true; }
void unlock() { locked_ = false; input::poke(); redraw = true; }
static void drawLock() {
  fb.fillSprite(col::BLACK);
  gfx::text(SCR_W / 2, 84, net::clockStr(), F_HUGE, col::WHITE, 1);
  gfx::text(SCR_W / 2, 120, net::dateStr(), F_MED, col::TEXT2, 1);
  int y = 160;
  for (size_t i = 0; i < nots.size() && i < 3; i++, y += 44) {
    gfx::rrect(10, y, 220, 38, 10, col::SURFACE, col::BLACK);
    gfx::text(20, y + 12, gfx::fit(nots[i].title, 200, F_SMALL), F_SMALL, col::TEXT, 0);
    gfx::text(20, y + 28, gfx::fit(nots[i].body, 200, F_TINY), F_TINY, col::TEXT2, 0);
  }
  gfx::icon(IC_LOCK, SCR_W / 2, 282, 18, col::TEXT2, col::BLACK);
  gfx::text(SCR_W / 2, 303, "Swipe up to unlock", F_TINY, col::TEXT2, 1);
}

// ------------------------------------------------------------------ rendering
static void renderNoFlush() {
  if (stk.empty()) return;
  if (locked_) { drawLock(); gfx::dirtyAll(); return; }
  size_t base = stk.size() - 1; while (base > 0 && stk[base]->overlay) base--;
  bg();
  for (size_t i = base; i < stk.size(); i++) stk[i]->draw();
  if (shadeY > 0) drawShade();
  drawStatus(); drawNav();
  if (busyOn) drawBusy();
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
  if (slide) { renderNoFlush(); gfx::transitionSlide(snap, true, CY, CH, 5); gfx::markClean(); }
  redraw = true;
}
void pop() {
  if (stk.size() <= 1) return;
  Screen* t = stk.back(); bool slide = animOK() && !t->overlay && !locked_;
  if (slide) gfx::snapshot(snap);
  stk.pop_back(); t->onLeave(); graveyard.push_back(t);
  if (slide) { renderNoFlush(); gfx::transitionSlide(snap, false, CY, CH, 5); gfx::markClean(); }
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
    else if (e.ph == TouchEvt::UP && lockStartY - e.y > 70) unlock();
    return;
  }
  if (busyOn) {
    if (e.ph == TouchEvt::UP && busyCancellable && hit(e.x, e.y, 70, 160, 100, 40)) busyCancelled = true;
    return;
  }
  if (e.ph == TouchEvt::DOWN) {
    if (shadeY > 0) zone = Z_SHADE;
    else if (e.y < SB_H + 4) zone = Z_PULL;
    else if (e.y >= SCR_H - NAV_H) { zone = Z_NAV; navPress = e.x / 80; redraw = true; }
    else zone = Z_APP;
  }
  switch (zone) {
    case Z_PULL:
      if (e.ph == TouchEvt::DOWN) { shadeStartY = e.y; shadeBase = 0; shadeDrag = true; }
      else if (e.ph == TouchEvt::MOVE && shadeDrag) { shadeY = constrain(e.y - shadeStartY, 0, SHADE_H); shadeTarget = shadeY; redraw = true; }
      else if (e.ph == TouchEvt::UP) { shadeDrag = false; shadeTarget = shadeY > 50 ? SHADE_H : 0; redraw = true; }
      break;
    case Z_SHADE: shadeTouch(e); break;
    case Z_NAV:
      if (e.ph == TouchEvt::UP) {
        int idx = navPress; navPress = -1; redraw = true;
        if (e.y >= SCR_H - NAV_H && e.x / 80 == idx) {
          if (idx == 0) back();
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

// ------------------------------------------------------------------ ListScreen
void ListScreen::layout() {
  float h = 0; for (auto& it : items) h += heightOf(it);
  sc.maxPos = max(0.0f, h - BODY_H + 8);
}
void ListScreen::refresh() {
  if (rebuild) { float p = sc.pos; items.clear(); rebuild(*this); sc.pos = p; }
  layout(); invalidate();
}
int ListScreen::rowAt(int y) {
  float yy = BODY_Y - sc.pos;
  for (size_t i = 0; i < items.size(); i++) { int h = heightOf(items[i]); if (y >= yy && y < yy + h) return i; yy += h; }
  return -1;
}
// Text that does not fit is cut with ".."; while the row is held (finger "hovering"), it scrolls like a marquee.
static String marquee(const String& s, int maxw, FontId f, int off) {
  if (gfx::textW(s, f) <= maxw) return s;
  if (off <= 0) return gfx::fit(s, maxw, f);
  String loop = s + "     "; int n = loop.length(); String t = loop + loop; String out;
  int st = off % n;
  for (int i = st; i < (int)t.length(); i++) { String nx = out + t[i]; if (gfx::textW(nx, f) > maxw) break; out = nx; }
  return out;
}
void ListScreen::draw() {
  float yy = BODY_Y - sc.pos;
  for (size_t i = 0; i < items.size(); i++) {
    Item& it = items[i]; int h = heightOf(it), y = (int)yy; yy += h;
    if (y + h < BODY_Y || y > CY + CH) continue;
    if (it.kind == Item::HEADER) { gfx::text(14, y + 18, it.title, F_SMALL, col::ACCENT, 0); continue; }
    if ((int)i == pressed) fb.fillRect(0, y, SCR_W, h, col::SURFACE);
    int tx = 14;
    if (it.icon != IC_NONE) { gfx::circle(26, y + h / 2, 16, it.iconCol, (int)i == pressed ? col::SURFACE : col::BG); gfx::icon(it.icon, 26, y + h / 2, 18, col::WHITE, it.iconCol); tx = 52; }
    int rw = it.kind == Item::SWITCH ? 54 : it.kind == Item::NAV ? 26 : 8;
    if (it.value.length()) rw += gfx::textW(it.value, F_SMALL) + 6;
    int maxw = SCR_W - tx - rw - 4;
    bool hasSub = it.sub.length() > 0;
    uint16_t tc = it.kind == Item::BUTTON ? col::ACCENT : it.titleCol;
    gfx::text(tx, y + (hasSub ? h / 2 - 8 : h / 2), marquee(it.title, maxw, F_SMALL, (int)i == pressed ? marq : 0), F_SMALL, tc, 0);
    if (hasSub) gfx::text(tx, y + h / 2 + 10, marquee(it.sub, maxw, F_TINY, (int)i == pressed ? marq : 0), F_TINY, col::TEXT2, 0);
    if (it.value.length()) gfx::text(SCR_W - (it.kind == Item::NAV ? 26 : 12), y + h / 2, it.value, F_SMALL, col::TEXT2, 2);
    if (it.kind == Item::SWITCH) sw(SCR_W - 48, y + h / 2 - 10, it.on);
    if (it.kind == Item::NAV) gfx::icon(IC_CHEV, SCR_W - 14, y + h / 2, 14, col::TEXT2, (int)i == pressed ? col::SURFACE : col::BG);
    fb.drawFastHLine(tx, y + h - 1, SCR_W - tx, col::SURFACE);
  }
  if (items.empty()) gfx::text(SCR_W / 2, BODY_Y + 60, emptyText, F_SMALL, col::TEXT2, 1);
  appBar(title, actionIcon);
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
    int m = (int)((millis() - downT - 350) / 90) + 1; if (!items[pressed].onLong) longDone = true;   // holding to read must not trigger the row on release
    if (m != marq) { marq = m; invalidate(); }
  }
  if (pressed >= 0 && pressed < (int)items.size() && !longDone && items[pressed].onLong && millis() - downT > 550) {
    longDone = true;
    if (pressed < (int)items.size() && items[pressed].onLong) { int p = pressed; pressed = -1; auto f = items[p].onLong; f(); invalidate(); }
  }
}
}  // namespace ui
