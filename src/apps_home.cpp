#include <algorithm>
#include <memory>
#include "apps.h"
#include "net.h"
#include "settings.h"
#include "storage.h"
#include "appstore.h"
#include "weather_icons.h"

namespace apps {
static std::vector<AppEntry> registry;
static std::vector<String> recents;

std::vector<AppEntry>& all() { return registry; }
const AppEntry* find(const String& id) { for (auto& a : registry) if (a.id == id) return &a; return nullptr; }

void init() {
  registry.clear();
  auto add = [](const char* id, const char* name, int icon, uint16_t c, std::function<ui::Screen*()> mk) {
    AppEntry e; e.id = id; e.name = name; e.icon = icon; e.color = c; e.make = mk; registry.push_back(e);
  };
  add("settings", "Settings", IC_SETTINGS, RGB(142, 142, 147), [] { return makeSettings(); });
  add("files", "Files", IC_FOLDER, RGB(255, 159, 10), [] { return makeFiles(); });
  add("store", "App Store", IC_STORE, RGB(10, 132, 255), [] { return makeStore(); });
  add("clock", "Clock", IC_CLOCK, RGB(72, 72, 80), [] { return makeClock(); });
  add("weather", "Weather", IC_WEATHER, RGB(50, 173, 230), [] { return makeWeather(); });
  add("phone", "Phone Link", IC_BT, RGB(48, 209, 88), [] { return makePhone(); });
  add("notes", "Notes", IC_NOTES, RGB(255, 204, 0), [] { return makeNotes(); });
  add("calc", "Calculator", IC_CALC, RGB(255, 149, 0), [] { return makeCalc(); });
  add("snake", "Snake", IC_SNAKE, RGB(52, 199, 89), [] { return makeSnake(); });
  add("2048", "2048", IC_2048, RGB(255, 99, 71), [] { return make2048(); });
  add("browser", "Browser", IC_COMPASS, RGB(10, 132, 255), [] { return makeBrowser(); });
  add("update", "Updates", IC_UPDATE, RGB(175, 82, 222), [] { return makeUpdate(); });
  rescan();
}

void rescan() {
  registry.erase(std::remove_if(registry.begin(), registry.end(), [](const AppEntry& a) { return !a.builtin; }), registry.end());
  for (auto& m : appstore::installed()) {
    AppEntry e; e.id = m.id; e.name = m.name; e.builtin = false; e.dir = m.dir; e.icon = IC_NONE; e.glyph = m.glyph; e.color = m.color;
    String d = m.dir; e.make = [d] { return makeLua(d); };
    registry.push_back(e);
  }
  ui::invalidate();
}

void launch(const String& id) {
  const AppEntry* a = find(id);
  if (!a) return;
  recents.erase(std::remove(recents.begin(), recents.end(), id), recents.end());
  recents.insert(recents.begin(), id); if (recents.size() > 8) recents.pop_back();
  ui::push(a->make());
}

void showRecents() {
  auto* l = new ui::ListScreen("Recent apps");
  l->emptyText = "No recent apps";
  l->actionIcon = IC_TRASH; l->onAction = [l] { recents.clear(); l->refresh(); };
  l->rebuild = [](ui::ListScreen& s) {
    for (auto& id : recents) {
      const AppEntry* a = find(id); if (!a) continue; ui::Item it; it.title = a->name; it.icon = a->icon; it.iconCol = a->color; it.kind = ui::Item::NAV;
      String sid = id; it.onTap = [sid] { ui::goHome(); launch(sid); }; s.items.push_back(it);
    }
  };
  ui::push(l);
}

// ------------------------------------------------------------------ launcher
class Home : public ui::Screen {
  float off = 0, target = 0; bool dragging = false; float base = 0; int pressedIdx = -1; uint32_t downT = 0; bool longDone = false; bool horiz = false;
  static constexpr int COLS = 4, CELLW = 60, ICON = 46, CAP0 = 8, CAP = 12, DOCK_Y = ui::CY + ui::CH - 60, DOCK_H = 56;
  std::vector<int> grid, dock;
  bool wallpaper() const override { return true; }
  void build() {
    grid.clear(); dock.clear();
    static const char* favs[4] = {"settings", "browser", "files", "store"};
    for (int f = 0; f < 4; f++) for (size_t i = 0; i < registry.size(); i++) if (registry[i].id == favs[f]) dock.push_back(i);
    for (size_t i = 0; i < registry.size(); i++) if (std::find(dock.begin(), dock.end(), (int)i) == dock.end()) grid.push_back(i);
  }
  int pages() { build(); int n = grid.size(); return n <= CAP0 ? 1 : 1 + (n - CAP0 + CAP - 1) / CAP; }
  static void slot(int k, int& pg, int& cx, int& cy) {
    int s; if (k < CAP0) { pg = 0; s = k; } else { pg = 1 + (k - CAP0) / CAP; s = (k - CAP0) % CAP; }
    int gy = pg == 0 ? ui::CY + 76 : ui::CY + 14;
    cx = (s % COLS) * CELLW + CELLW / 2; cy = gy + (s / COLS) * 64 + ICON / 2;
  }
  int idxAt(int x, int y) {
    build();
    if (y >= DOCK_Y && y < DOCK_Y + DOCK_H) { int d = (x - 12) / 54; return (x >= 12 && d >= 0 && d < (int)dock.size()) ? dock[d] : -1; }
    int pgNow = (int)(off / SCR_W + 0.5f); if (fabsf(off - pgNow * SCR_W) > 2) return -1;
    for (size_t k = 0; k < grid.size(); k++) { int pg, cx, cy; slot(k, pg, cx, cy); if (pg == pgNow && abs(x - cx) < CELLW / 2 && y >= cy - ICON / 2 - 2 && y < cy + ICON / 2 + 16) return grid[k]; }
    return -1;
  }
  void icon(int i, int cx, int cy, bool label, uint16_t fg) {
    AppEntry& a = registry[i]; bool pr = i == pressedIdx;
    ui::appIcon(cx, cy, pr ? 21 : 23, a.icon, a.color, a.glyph.length() ? a.glyph : a.name.substring(0, 1));
    if (label) {
      String t = gfx::fit(a.name, 58, F_TINY);
      if (gfx::isDark()) gfx::text(cx, cy + ICON / 2 + 11, t, F_TINY, RGB(0, 0, 0), 1);
      gfx::text(cx, cy + ICON / 2 + 10, t, F_TINY, fg, 1);
    }
  }
 public:
  Home() { fps = 0; }
  void draw() override {
    build();
    bool dk = gfx::isDark(); uint16_t fg = dk ? col::WHITE : RGB(20, 20, 24), fg2 = dk ? RGB(210, 210, 220) : RGB(70, 70, 78);
    int np = pages();
    // widget (page 1)
    int wx = 12 - (int)off;
    if (wx > -SCR_W) {
      gfx::squircle(wx, ui::CY + 8, 216, 64, 20, dk ? col::BLACK : col::WHITE, dk ? 90 : 120);
      gfx::squircleRing(wx, ui::CY + 8, 216, 64, 20, 1, col::WHITE, dk ? 40 : 90);
      gfx::text(wx + 14, ui::CY + 33, net::clockStr(), F_HUGE, fg, 0);
      gfx::text(wx + 15, ui::CY + 58, net::dateStr(), F_TINY, fg2, 0);
      const net::Weather& w = net::weather();
      if (w.valid) {
        char b[16]; snprintf(b, sizeof b, "%.0f\x7F", w.temp);
        drawWeatherIcon(w.code, wx + 216 - 64, ui::CY + 30, 28, 0);
        gfx::text(wx + 216 - 14, ui::CY + 28, b, F_MED, fg, 2);
        gfx::text(wx + 216 - 14, ui::CY + 52, gfx::fit(w.city.length() ? w.city : String("Weather"), 80, F_TINY), F_TINY, fg2, 2);
      } else if (net::connected()) gfx::text(wx + 216 - 14, ui::CY + 40, gfx::fit(net::ssid(), 90, F_SMALL), F_SMALL, fg2, 2);
    }
    for (size_t k = 0; k < grid.size(); k++) {
      int pg, cx, cy; slot(k, pg, cx, cy); int x = cx + pg * SCR_W - (int)off;
      if (x < -CELLW || x > SCR_W + CELLW) continue;
      icon(grid[k], x, cy, true, fg);
    }
    // page dots
    int cur = (int)(off / SCR_W + 0.5f);
    if (np > 1) for (int i = 0; i < np; i++) { int x = SCR_W / 2 + (int)((i - (np - 1) * 0.5f) * 11); gfx::disc(x, DOCK_Y - 6, 2.3f, fg, i == cur ? 235 : 90); }
    // dock
    gfx::squircle(10, DOCK_Y, 220, DOCK_H, 20, dk ? col::BLACK : col::WHITE, dk ? 100 : 130);
    gfx::squircleRing(10, DOCK_Y, 220, DOCK_H, 20, 1, col::WHITE, dk ? 40 : 90);
    for (size_t d = 0; d < dock.size(); d++) icon(dock[d], 12 + d * 54 + 27 + 0, DOCK_Y + DOCK_H / 2, false, fg);
  }
  void onTouch(const TouchEvt& e) override {
    if (e.ph == TouchEvt::DOWN) { pressedIdx = idxAt(e.x, e.y); downT = millis(); longDone = false; dragging = false; base = off; horiz = false; }
    else if (e.ph == TouchEvt::MOVE) {
      if (e.moved && abs(e.dx()) > abs(e.dy()) && e.y >= ui::CY + 8) horiz = true;
      if (horiz) { dragging = true; pressedIdx = -1; off = constrain(base - e.dx(), -40.0f, (pages() - 1) * (float)SCR_W + 40); target = off; }
      else if (e.moved) pressedIdx = -1;
    } else if (e.ph == TouchEvt::UP) {
      int p = pressedIdx; pressedIdx = -1;
      if (dragging) {
        int pg = (int)(base / SCR_W + 0.5f);
        if (e.dx() < -45) pg++; else if (e.dx() > 45) pg--;
        pg = constrain(pg, 0, pages() - 1); target = pg * SCR_W; dragging = false;
      } else if (e.isTap() && p >= 0 && !longDone) launch(registry[p].id);
    }
  }
  void onTick(uint32_t) override {
    if (!dragging && fabsf(off - target) > 0.5f) { off += (target - off) * (cfg.anim ? 0.45f : 1.0f); if (fabsf(off - target) < 1) off = target; ui::invalidate(); }
    if (pressedIdx >= 0 && !longDone && millis() - downT > 600) {
      longDone = true; int i = pressedIdx; pressedIdx = -1;
      AppEntry a = registry[i];
      if (!a.builtin) ui::menu(a.name, {{"Open", [a] { launch(a.id); }}, {"Uninstall", [a] {
        ui::confirm("Uninstall " + a.name + "?", "The app and its data will be removed from the SD card.", [a] { appstore::uninstall(a.id); rescan(); ui::toast("Uninstalled"); }, "Uninstall"); }}});
      else ui::toast(a.name);
    }
  }
  bool onBack() override { if (target > 0) { target = 0; ui::invalidate(); return true; } return false; }
};
ui::Screen* makeHome() { return new Home(); }
}  // namespace apps
