// Screenshot simulator driver: runs the real UI loop on a virtual clock with scripted touches.
// usage: sim <outdir> <script>   script lines: tap x y | drag x0 y0 x1 y1 [steps] | hold x y ms | wait ms | shot name | back | theme dark|light | wall n | lock | key short
#include "Arduino.h"
#include "gfx.h"
#include "ui.h"
#include "input.h"
#include "settings.h"
#include "apps.h"
#include "net.h"
#include "storage.h"
#include "phone.h"
extern uint32_t simNow; extern uint16_t simDisplay[];
void simPushTouch(const TouchEvt& e);
static void step(int ms) { for (int i = 0; i < ms; i += 20) { simNow += 20; apps::clockPoll(); ui::run(); } }
static void shot(const char* dir, const char* name) {
  for (int i = 0; i < 3; i++) step(20);
  char p[512]; snprintf(p, sizeof p, "%s/%s.ppm", dir, name);
  FILE* f = fopen(p, "wb"); fprintf(f, "P6\n240 320\n255\n");
  for (int i = 0; i < 240 * 320; i++) { uint16_t v = simDisplay[i]; v = (v >> 8) | (v << 8); uint8_t r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31; uint8_t o[3] = {(uint8_t)(r << 3 | r >> 2), (uint8_t)(g << 2 | g >> 4), (uint8_t)(b << 3 | b >> 2)}; fwrite(o, 1, 3, f); }
  fclose(f);
}
static void touch(TouchEvt::Phase ph, int x, int y, int sx, int sy, uint32_t t0, bool moved) {
  TouchEvt e; e.ph = ph; e.x = x; e.y = y; e.sx = sx; e.sy = sy; e.t0 = t0; e.moved = moved; simPushTouch(e); step(20);
}
static void drag(int x0, int y0, int x1, int y1, int n) {
  uint32_t t0 = simNow; touch(TouchEvt::DOWN, x0, y0, x0, y0, t0, false);
  for (int i = 1; i <= n; i++) { int x = x0 + (x1 - x0) * i / n, y = y0 + (y1 - y0) * i / n; touch(TouchEvt::MOVE, x, y, x0, y0, t0, true); }
  touch(TouchEvt::UP, x1, y1, x0, y0, t0, true);
}
int main(int argc, char** argv) {
  if (argc < 3) return 1;
  cfg.load(); gfx::begin(); gfx::wallpaper = cfg.wall; gfx::setTheme(cfg.dark);
  net::toastCb = [](const String& m) { ui::toast(m); };
  apps::init(); ui::onRecents = [] { apps::showRecents(); };
  ui::begin(apps::makeHome());
  step(200);
  FILE* s = fopen(argv[2], "r"); char line[512];
  while (fgets(line, sizeof line, s)) {
    char c[64], a[64]; int x, y, x1, y1, n;
    if (line[0] == '#' || line[0] == '\n') continue;
    if (sscanf(line, "tap %d %d", &x, &y) == 2) { uint32_t t0 = simNow; touch(TouchEvt::DOWN, x, y, x, y, t0, false); step(60); touch(TouchEvt::UP, x, y, x, y, t0, false); step(500); }
    else if (sscanf(line, "drag %d %d %d %d %d", &x, &y, &x1, &y1, &n) == 5) { drag(x, y, x1, y1, n); step(400); }
    else if (sscanf(line, "pan %d %d %d %d", &x, &y, &y1, &n) == 4) { uint32_t t0 = simNow; touch(TouchEvt::DOWN, x, y, x, y, t0, false); for (int i = 1; i <= n; i++) touch(TouchEvt::MOVE, x, y + (y1 - y) * i / n, x, y, t0, true); step(200); touch(TouchEvt::UP, x, y1, x, y, t0, true); step(600); }
    else if (!strncmp(line, "poly ", 5)) {   // poly x y x y ... : finger path through the given points
      int v[64], k = 0; char* q = line + 5; int off;
      while (k < 64 && sscanf(q, "%d%n", &v[k], &off) == 1) { q += off; k++; }
      uint32_t t0 = simNow; touch(TouchEvt::DOWN, v[0], v[1], v[0], v[1], t0, false);
      for (int i = 2; i + 1 < k; i += 2) for (int st = 1; st <= 8; st++) touch(TouchEvt::MOVE, v[i - 2] + (v[i] - v[i - 2]) * st / 8, v[i - 1] + (v[i + 1] - v[i - 1]) * st / 8, v[0], v[1], t0, true);
      if (!strncmp(line, "poly hold", 9)) { step(10); } else { touch(TouchEvt::UP, v[k - 2], v[k - 1], v[0], v[1], t0, true); step(300); }
    }
    else if (sscanf(line, "hold %d %d %d", &x, &y, &n) == 3) { uint32_t t0 = simNow; touch(TouchEvt::DOWN, x, y, x, y, t0, false); step(n); touch(TouchEvt::UP, x, y, x, y, t0, false); step(300); }
    else if (sscanf(line, "wait %d", &n) == 1) step(n);
    else if (sscanf(line, "shot %63s", c) == 1) shot(argv[1], c);
    else if (!strncmp(line, "back", 4)) { ui::back(); step(500); }
    else if (!strncmp(line, "lock", 4)) { ui::lock(); step(200); }
    else if (sscanf(line, "theme %63s", a) == 1) { cfg.dark = !strcmp(a, "dark"); gfx::setTheme(cfg.dark); ui::invalidate(); step(100); }
    else if (sscanf(line, "wall %d", &n) == 1) { gfx::wallpaper = n; cfg.wall = n; ui::invalidate(); step(100); }
    else if (sscanf(line, "launch %63s", a) == 1) { apps::launch(a); step(500); }
    else if (sscanf(line, "notify %63s", a) == 1) { ui::notify(a, "New message", "Hey, are we still on for lunch today?"); step(400); }
    else if (!strncmp(line, "recents", 7)) { apps::showRecents(); step(500); }
    else if (sscanf(line, "toast %63s", a) == 1) { ui::toast(a); step(200); }
  }
  return 0;
}
