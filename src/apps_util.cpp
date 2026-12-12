#include "apps.h"
#include "net.h"
#include "settings.h"
#include "phone.h"
#include "weather_icons.h"
#include <math.h>
#include <time.h>

namespace apps {
using gfx::fb;

// =================================================================== Clock / stopwatch / timer
static bool swRun = false; static uint32_t swStart = 0, swAcc = 0; static std::vector<uint32_t> laps;
static bool tmRun = false, tmRing = false; static uint32_t tmSet = 300000, tmEnd = 0, tmLeft = 300000;

void clockPoll() {      // called from loop(): fires the timer even when the Clock app is closed
  if (tmRun && (int32_t)(millis() - tmEnd) >= 0) { tmRun = false; tmRing = true; tmLeft = 0; ui::notify("Timer", "Time's up!", ""); }
}
static uint32_t swNow() { return swAcc + (swRun ? millis() - swStart : 0); }
static String mmss(uint32_t ms, bool cs) { char b[20]; if (cs) snprintf(b, sizeof b, "%02u:%02u.%02u", (unsigned)(ms / 60000), (unsigned)(ms / 1000 % 60), (unsigned)(ms / 10 % 100)); else snprintf(b, sizeof b, "%02u:%02u", (unsigned)(ms / 60000), (unsigned)(ms / 1000 % 60)); return b; }

class ClockApp : public ui::Screen {
  int tab = 0;
  static constexpr int BY = ui::CY + 36;
 public:
  ClockApp() { fps = 2; }
  void draw() override {
    // tabs
    const char* names[3] = {"Clock", "Stopwatch", "Timer"};
    gfx::squircle(14, ui::CY + 6, 212, 30, 9, col::SURFACE); gfx::squircle(14 + tab * 71 + 2, ui::CY + 8, 69, 26, 7, col::SURF2);
    for (int i = 0; i < 3; i++) { gfx::text(14 + i * 71 + 36, ui::CY + 21, names[i], F_SMALL, i == tab ? col::TEXT : col::TEXT2, 1); }
    if (tab == 0) drawClock(); else if (tab == 1) drawStopwatch(); else drawTimer();
  }
  void drawClock() {
    time_t t = time(nullptr); struct tm lt; localtime_r(&t, &lt);
    int cx = 120, cy = BY + 84, R = 76;
    gfx::circle(cx, cy, R + 4, col::SURFACE, col::BG); gfx::circle(cx, cy, R, col::BG, col::SURFACE);
    for (int i = 0; i < 12; i++) { float a = i * 0.523599f; int r0 = R - (i % 3 == 0 ? 12 : 7); gfx::line(cx + r0 * sinf(a), cy - r0 * cosf(a), cx + (R - 2) * sinf(a), cy - (R - 2) * cosf(a), i % 3 == 0 ? 3 : 2, i % 3 == 0 ? col::TEXT : col::TEXT2); }
    if (net::timeValid()) {
      float ha = ((lt.tm_hour % 12) + lt.tm_min / 60.0f) * 0.523599f, ma = (lt.tm_min + lt.tm_sec / 60.0f) * 0.104720f, sa = lt.tm_sec * 0.104720f;
      gfx::line(cx, cy, cx + 44 * sinf(ha), cy - 44 * cosf(ha), 5, col::TEXT);
      gfx::line(cx, cy, cx + 64 * sinf(ma), cy - 64 * cosf(ma), 3, col::TEXT);
      gfx::line(cx - 12 * sinf(sa), cy + 12 * cosf(sa), cx + 72 * sinf(sa), cy - 72 * cosf(sa), 2, col::ACCENT);
    }
    gfx::circle(cx, cy, 5, col::ACCENT, col::BG);
    gfx::text(120, BY + 188, net::clockStr(true), F_BIG, col::TEXT, 1);
    gfx::text(120, BY + 212, net::timeValid() ? net::dateStr() : "Connect to Wi-Fi to set the time", F_SMALL, col::TEXT2, 1);
  }
  void drawStopwatch() {
    gfx::text(120, BY + 52, mmss(swNow(), true), F_HUGE, col::TEXT, 1);
    ui::button(20, BY + 96, 96, 40, swRun ? "Stop" : "Start", swRun ? col::BAD : col::GOOD);
    ui::button(124, BY + 96, 96, 40, swRun ? "Lap" : "Reset", col::SURF2, col::TEXT);
    for (size_t i = 0; i < laps.size() && i < 6; i++) { size_t k = laps.size() - 1 - i; gfx::text(30, BY + 160 + i * 22, "Lap " + String(k + 1), F_SMALL, col::TEXT2, 0); gfx::text(210, BY + 160 + i * 22, mmss(laps[k] - (k ? laps[k - 1] : 0), true), F_SMALL, col::TEXT, 2); }
  }
  void drawTimer() {
    uint32_t left = tmRun ? max<int32_t>(0, (int32_t)(tmEnd - millis())) : tmLeft;
    bool flash = tmRing && ((millis() / 400) & 1);
    gfx::text(120, BY + 60, mmss(left + (tmRun ? 999 : 0), false), F_HUGE, flash ? col::BAD : col::TEXT, 1);
    ui::progress(30, BY + 92, 180, 6, tmSet ? (int)(100 - (uint64_t)left * 100 / tmSet) : 0, col::ACCENT);
    if (!tmRun && !tmRing) { ui::button(16, BY + 112, 68, 34, "-1m", col::SURF2, col::TEXT); ui::button(86, BY + 112, 68, 34, "+1m", col::SURF2, col::TEXT); ui::button(156, BY + 112, 68, 34, "+5m", col::SURF2, col::TEXT); }
    if (tmRing) ui::button(20, BY + 160, 200, 44, "Dismiss", col::BAD);
    else { ui::button(20, BY + 160, 96, 44, tmRun ? "Pause" : "Start", tmRun ? col::WARN : col::GOOD, col::BLACK); ui::button(124, BY + 160, 96, 44, "Reset", col::SURF2, col::TEXT); }
  }
  void onTick(uint32_t) override {
    bool running = (tab == 1 && swRun) || (tab == 2 && (tmRun || tmRing)); fps = running ? 20 : 2; keepAwake = running || tmRing;
  }
  void onTouch(const TouchEvt& e) override {
    if (e.ph != TouchEvt::UP || !e.isTap()) return;
    if (e.y < ui::CY + 36) { tab = constrain((e.x - 14) / 71, 0, 2); return; }
    int y = e.y - BY;
    if (tab == 1) {
      if (hit(e.x, y, 20, 96, 96, 40)) { if (swRun) { swAcc += millis() - swStart; swRun = false; } else { swStart = millis(); swRun = true; } }
      else if (hit(e.x, y, 124, 96, 96, 40)) { if (swRun) laps.push_back(swNow()); else { swAcc = 0; laps.clear(); } }
    } else if (tab == 2) {
      if (tmRing) { if (hit(e.x, y, 20, 160, 200, 44)) { tmRing = false; tmLeft = tmSet; } return; }
      if (!tmRun) {
        if (hit(e.x, y, 16, 112, 68, 34)) { tmSet = max<int32_t>(60000, (int32_t)tmSet - 60000); tmLeft = tmSet; }
        else if (hit(e.x, y, 86, 112, 68, 34)) { tmSet = min<uint32_t>(5999000, tmSet + 60000); tmLeft = tmSet; }
        else if (hit(e.x, y, 156, 112, 68, 34)) { tmSet = min<uint32_t>(5999000, tmSet + 300000); tmLeft = tmSet; }
      }
      if (hit(e.x, y, 20, 160, 96, 44)) { if (tmRun) { tmLeft = max<int32_t>(0, (int32_t)(tmEnd - millis())); tmRun = false; } else { if (!tmLeft) tmLeft = tmSet; tmEnd = millis() + tmLeft; tmRun = true; } }
      else if (hit(e.x, y, 124, 160, 96, 44)) { tmRun = false; tmLeft = tmSet; }
    }
  }
};
ui::Screen* makeClock() { return new ClockApp(); }

// =================================================================== Weather
class WeatherApp : public ui::Screen {
  bool tried = false;
  void fetch() {
    if (!net::connected()) { ui::toast("Connect to Wi-Fi first"); return; }
    ui::busyBegin("Updating weather", false); ui::busyUpdate("Contacting open-meteo.com");
    bool ok = net::weatherFetch(); ui::busyEnd(); if (!ok) ui::toast("Weather failed: " + net::lastError());
  }
 public:
  void onEnter() override { }
  void onTick(uint32_t) override {
    const net::Weather& w = net::weather();
    if (!tried && net::connected() && (!w.valid || millis() - w.updated > 900000)) { tried = true; fetch(); }
  }
  void draw() override {
    const net::Weather& w = net::weather();
    ui::appBar("Weather", IC_SYNC);
    int y0 = ui::BODY_Y;
    if (!w.valid) { gfx::text(120, y0 + 90, net::connected() ? "No data yet - tap refresh" : "Connect to Wi-Fi to get the weather", F_SMALL, col::TEXT2, 1); return; }
    gfx::text(120, y0 + 18, gfx::fit(w.city.length() ? w.city : String("Your location"), 200, F_MED), F_MED, col::TEXT2, 1);
    drawWeatherIcon(w.code, 64, y0 + 76, 56, col::BG);
    char b[16]; snprintf(b, sizeof b, "%.0f", w.temp);
    gfx::text(116, y0 + 72, b, F_HUGE, col::TEXT, 0);
    gfx::text(116 + gfx::textW(b, F_HUGE) + 4, y0 + 62, cfg.tempF ? "\x7F" "F" : "\x7F" "C", F_MED, col::TEXT2, 0);
    gfx::text(120, y0 + 118, weatherText(w.code), F_MED, col::TEXT, 1);
    snprintf(b, sizeof b, "%d%%", w.hum); gfx::text(60, y0 + 146, "Humidity " + String(b), F_SMALL, col::TEXT2, 1);
    snprintf(b, sizeof b, "%.0f km/h", w.wind); gfx::text(180, y0 + 146, "Wind " + String(b), F_SMALL, col::TEXT2, 1);
    time_t now = time(nullptr);
    for (int i = 1; i < 4; i++) {
      int x = 8 + (i - 1) * 76; ui::card(x, y0 + 164, 72, 72);
      struct tm lt; time_t t = now + i * 86400; localtime_r(&t, &lt); char d[8]; strftime(d, sizeof d, "%a", &lt);
      gfx::text(x + 36, y0 + 178, net::timeValid() ? d : "+" + String(i), F_SMALL, col::TEXT2, 1);
      drawWeatherIcon(w.dcode[i], x + 36, y0 + 205, 26, col::SURFACE);
      snprintf(b, sizeof b, "%.0f/%.0f", w.hi[i], w.lo[i]); gfx::text(x + 36, y0 + 226, b, F_TINY, col::TEXT, 1);
    }
  }
  void onTouch(const TouchEvt& e) override {
    if (e.ph == TouchEvt::UP && e.isTap()) {
      if (ui::inActionBtn(e.x, e.y)) fetch();
      else if (e.y > ui::BODY_Y && e.y < ui::BODY_Y + 36) ui::textInput("Location as lat,lon", String(cfg.lat, 3) + "," + String(cfg.lon, 3), [this](const String& t) {
        int c = t.indexOf(','); if (c < 0) { ui::toast("Use format 12.34,56.78"); return; }
        cfg.lat = t.substring(0, c).toDouble(); cfg.lon = t.substring(c + 1).toDouble(); cfg.city = "Custom location"; cfg.save(); fetch(); });
    }
  }
};
ui::Screen* makeWeather() { return new WeatherApp(); }

// =================================================================== Calculator
class CalcApp : public ui::Screen {
  double acc = 0; char op = 0; String cur = "0", expr; bool fresh = true, err = false; int pressed = -1;
  static String fmt(double v) { char b[24]; snprintf(b, sizeof b, "%.8g", v); return b; }
  void commit() {
    double v = cur.toDouble();
    if (!op) acc = v;
    else switch (op) { case '+': acc += v; break; case '-': acc -= v; break; case '*': acc *= v; break; case '/': if (v == 0) { err = true; } else acc /= v; break; }
    cur = err ? "Error" : fmt(acc);
  }
  void key(char k) {
    if (err && k != 'C') return;
    if (isdigit(k) || k == '.') {
      if (fresh) { cur = k == '.' ? "0." : String(k); fresh = false; }
      else if (cur.length() < 12) { if (k == '.' && cur.indexOf('.') >= 0) return; cur = (cur == "0" && k != '.') ? String(k) : cur + k; }
    } else if (k == 'C') { acc = 0; op = 0; cur = "0"; expr = ""; fresh = true; err = false; }
    else if (k == 'N') { if (cur != "0") cur = cur.startsWith("-") ? cur.substring(1) : "-" + cur; }
    else if (k == '%') { cur = fmt(cur.toDouble() / 100); fresh = true; }
    else if (k == '=') { if (op) { commit(); op = 0; expr = ""; fresh = true; } }
    else { if (!fresh || !op) commit(); op = k; fresh = true; expr = fmt(acc) + " " + (k == '*' ? "x" : String(k)); }
  }

  struct K { const char* l; char c; int x, w, r; };
 public:
  static constexpr int KY = ui::CY + 70, KP = 40, KW = 58;
  void draw() override {
    int top = ui::CY;
    gfx::text(SCR_W - 16, top + 20, expr, F_SMALL, col::TEXT2, 2);
    FontId f = gfx::textW(cur, F_HUGE) > 208 ? F_BIG : F_HUGE;
    gfx::text(SCR_W - 16, top + 50, gfx::fit(cur, 208, f), f, err ? col::BAD : col::TEXT, 2);
    static const K ks[] = {{"C", 'C', 0, 1, 0}, {"+/-", 'N', 1, 1, 0}, {"%", '%', 2, 1, 0}, {"/", '/', 3, 1, 0}, {"7", '7', 0, 1, 1}, {"8", '8', 1, 1, 1}, {"9", '9', 2, 1, 1}, {"x", '*', 3, 1, 1},
                           {"4", '4', 0, 1, 2}, {"5", '5', 1, 1, 2}, {"6", '6', 2, 1, 2}, {"-", '-', 3, 1, 2}, {"1", '1', 0, 1, 3}, {"2", '2', 1, 1, 3}, {"3", '3', 2, 1, 3}, {"+", '+', 3, 1, 3},
                           {"0", '0', 0, 2, 4}, {".", '.', 2, 1, 4}, {"=", '=', 3, 1, 4}};
    bool dk = gfx::isDark();
    for (size_t i = 0; i < sizeof ks / sizeof ks[0]; i++) {
      const K& k = ks[i]; int x = 7 + k.x * KW, y = KY + k.r * KP, w = k.w * KW - 6;
      bool opk = strchr("/*-+=", k.c) != nullptr, fn = strchr("CN%", k.c) != nullptr;
      uint16_t orange = RGB(255, 159, 10), c = opk ? orange : fn ? (dk ? RGB(165, 165, 170) : RGB(200, 200, 206)) : (dk ? RGB(51, 51, 54) : col::WHITE);
      uint16_t fg = fn ? RGB(10, 10, 12) : opk ? col::WHITE : col::TEXT;
      if ((int)i == pressed) c = opk ? gfx::lighten(c, 0.35f) : fn ? gfx::lighten(c, 0.3f) : gfx::lighten(c, 0.25f);
      gfx::squircle(x, y, w, 36, 18, c); gfx::textBox(x, y, w, 36, k.l, F_MED, fg, 1);
    }
  }
  void onTouch(const TouchEvt& e) override {
    static const char kc[] = "CN%/789*456-123+0.=";
    auto idx = [&](int x, int y) -> int {
      int r = (y - KY) / KP, c = (x - 4) / KW; if (y < KY || r > 4 || r < 0 || c < 0 || c > 3) return -1;
      if (r == 4) return c < 2 ? 16 : c == 2 ? 17 : 18;
      return r * 4 + c;
    };
    if (e.ph == TouchEvt::DOWN) pressed = idx(e.x, e.y);
    else if (e.ph == TouchEvt::UP) { int p = pressed; pressed = -1; if (p >= 0 && p == idx(e.x, e.y) && !e.moved) key(kc[p]); }
  }
};
ui::Screen* makeCalc() { return new CalcApp(); }

// =================================================================== Phone link
class PhoneApp : public ui::Screen {
  size_t lastLog = 0;
 public:
  PhoneApp() { fps = 2; }
  void draw() override {
    ui::appBar("Phone Link");
    int y = ui::BODY_Y + 8; bool on = phone::enabled(), cn = phone::connected();
    ui::card(12, y, 216, 56);
    gfx::circle(40, y + 28, 18, cn ? col::ACCENT : on ? col::SURF2 : col::SURFACE, col::SURFACE); gfx::icon(IC_BT, 40, y + 28, 20, on ? col::WHITE : col::TEXT2, cn ? col::ACCENT : on ? col::SURF2 : col::SURFACE);
    gfx::text(66, y + 20, cn ? "Connected" : on ? "Waiting for phone" : "Bluetooth is off", F_SMALL, col::TEXT, 0);
    gfx::text(66, y + 38, on ? "Visible as " + cfg.devName : "Tap switch to enable", F_TINY, col::TEXT2, 0);
    ui::sw(170, y + 14, on);
    auto& lg = phone::log(); int ly = y + 66;
    if (lg.empty()) {
      std::vector<String> ln; gfx::wrap("Pair from any BLE terminal app (nRF Connect, Serial Bluetooth Terminal): connect to the name above, open the Nordic UART service and write lines such as\nN|Title|Message  - show a notification\nT|<unix time>|<tz minutes>  - set the clock\nor any text for a chat message.", 216, F_TINY, ln);
      for (size_t i = 0; i < ln.size(); i++) gfx::text(12, ly + 8 + i * 12, ln[i], F_TINY, col::TEXT2, 0);
    } else {
      int n = min<int>(lg.size(), 9);
      for (int i = 0; i < n; i++) { auto& m = lg[lg.size() - n + i]; gfx::text(12, ly + 8 + i * 18, (m.fromPhone ? "< " : "> ") + gfx::fit(m.text, 200, F_SMALL), F_SMALL, m.fromPhone ? col::ACCENT : col::TEXT2, 0); }
    }
    int by = ui::CY + ui::CH - 40;
    ui::button(12, by, 66, 36, "Ping", col::SURFACE, col::ACCENT); ui::button(84, by, 66, 36, "Find", col::SURFACE, col::ACCENT); ui::button(156, by, 72, 36, "Send...", col::ACCENT);
  }
  void onTick(uint32_t) override { if (phone::log().size() != lastLog) { lastLog = phone::log().size(); ui::invalidate(); } }
  void onTouch(const TouchEvt& e) override {
    if (e.ph != TouchEvt::UP || !e.isTap()) return;
    int y = ui::BODY_Y + 8, by = ui::CY + ui::CH - 40;
    if (hit(e.x, e.y, 160, y + 6, 68, 44)) { phone::setEnabled(!phone::enabled()); ui::invalidate(); }
    else if (hit(e.x, e.y, 12, by, 66, 36)) phone::send("PING");
    else if (hit(e.x, e.y, 84, by, 66, 36)) phone::send("FIND");
    else if (hit(e.x, e.y, 156, by, 72, 36)) ui::textInput("Message to phone", "", [](const String& t) { if (t.length()) phone::send("MSG|" + t); });
  }
};
ui::Screen* makePhone() { return new PhoneApp(); }
}  // namespace apps
