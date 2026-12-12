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
  add("settings", "Settings", IC_SETTINGS, RGB(96, 125, 139), [] { return makeSettings(); });
  add("files", "Files", IC_FOLDER, RGB(255, 152, 0), [] { return makeFiles(); });
  add("store", "App Store", IC_STORE, RGB(30, 136, 229), [] { return makeStore(); });
  add("clock", "Clock", IC_CLOCK, RGB(0, 150, 136), [] { return makeClock(); });
  add("weather", "Weather", IC_WEATHER, RGB(3, 169, 244), [] { return makeWeather(); });
  add("phone", "Phone Link", IC_BT, RGB(63, 81, 181), [] { return makePhone(); });
  add("notes", "Notes", IC_NOTES, RGB(251, 192, 45), [] { return makeNotes(); });
  add("calc", "Calculator", IC_CALC, RGB(244, 81, 30), [] { return makeCalc(); });
  add("snake", "Snake", IC_SNAKE, RGB(67, 160, 71), [] { return makeSnake(); });
  add("2048", "2048", IC_2048, RGB(237, 160, 40), [] { return make2048(); });
  add("update", "Updates", IC_UPDATE, RGB(142, 36, 170), [] { return makeUpdate(); });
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
  static constexpr int COLS = 4, ROWS = 3, PER = COLS * ROWS, GY = ui::CY + 72, CELLW = 60, CELLH = 66;
  int pages() { int n = registry.size(); return max(1, (n + PER - 1) / PER); }
  int idxAt(int x, int y) {
    if (y < GY || y >= GY + ROWS * CELLH) return -1;
    int pg = (int)((off + x) / SCR_W + 0.001f); if (fabsf(off - pg * SCR_W) > 2) return -1;
    int c = x / CELLW, r = (y - GY) / CELLH; int i = pg * PER + r * COLS + c;
    return i < (int)registry.size() ? i : -1;
  }
 public:
  Home() { fps = 0; }
  void draw() override {
    // widget
    String t = net::clockStr();
    gfx::text(14, ui::CY + 30, t, F_HUGE, col::TEXT, 0);
    gfx::text(16, ui::CY + 58, net::dateStr(), F_SMALL, col::TEXT2, 0);
    const net::Weather& w = net::weather();
    if (w.valid) {
      char b[16]; snprintf(b, sizeof b, "%.0f%s", w.temp, cfg.tempF ? "F" : "C");
      drawWeatherIcon(w.code, SCR_W - 62, ui::CY + 26, 28, col::BG);
      gfx::text(SCR_W - 14, ui::CY + 26, b, F_MED, col::TEXT, 2);
      gfx::text(SCR_W - 14, ui::CY + 52, gfx::fit(w.city.length() ? w.city : String("Weather"), 100, F_SMALL), F_SMALL, col::TEXT2, 2);
    } else if (net::connected()) gfx::text(SCR_W - 14, ui::CY + 40, gfx::fit(net::ssid(), 100, F_SMALL), F_SMALL, col::TEXT2, 2);
    // pages
    int np = pages();
    for (int pg = 0; pg < np; pg++) {
      float px0 = pg * SCR_W - off; if (px0 <= -SCR_W || px0 >= SCR_W) continue;
      for (int k = 0; k < PER; k++) {
        int i = pg * PER + k; if (i >= (int)registry.size()) break;
        AppEntry& a = registry[i]; int cx = (int)px0 + (k % COLS) * CELLW + CELLW / 2, cy = GY + (k / COLS) * CELLH + 26;
        if (i == pressedIdx) gfx::circle(cx, cy, 25, col::SURF2, col::BG);
        ui::appIcon(cx, cy, 20, a.icon, a.color, a.glyph.length() ? a.glyph : a.name.substring(0, 1), i == pressedIdx ? col::SURF2 : col::BG);
        gfx::text(cx, cy + 32, gfx::fit(a.name, 58, F_SMALL), F_SMALL, col::TEXT, 1);
      }
    }
    if (np > 1) for (int i = 0; i < np; i++) { int x = SCR_W / 2 + (i - (np - 1) * 0.5f) * 12; gfx::circle(x, ui::CY + ui::CH - 6, i == (int)(off / SCR_W + 0.5f) ? 3 : 2, i == (int)(off / SCR_W + 0.5f) ? col::TEXT : col::SURF2, col::BG); }
  }
  void onTouch(const TouchEvt& e) override {
    if (e.ph == TouchEvt::DOWN) { pressedIdx = idxAt(e.x, e.y); downT = millis(); longDone = false; dragging = false; base = off; horiz = false; }
    else if (e.ph == TouchEvt::MOVE) {
      if (e.moved && abs(e.dx()) > abs(e.dy()) && e.y >= ui::CY + 72) horiz = true;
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
