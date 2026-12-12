#include "ui.h"

namespace ui {
using gfx::fb;

// ------------------------------------------------------------------ confirm / alert
class ConfirmScreen : public Screen {
  String title, msg, yesL; std::function<void()> yes; bool single; std::vector<String> lines; int h = 0;
 public:
  ConfirmScreen(const String& t, const String& m, std::function<void()> y, const String& yl, bool s) : title(t), msg(m), yesL(yl), yes(y), single(s) { overlay = true; }
  void onEnter() override { gfx::wrap(msg, 188, F_SMALL, lines); if (lines.size() > 7) lines.resize(7); h = 70 + lines.size() * 17 + 44; }
  int y0() const { return CY + (CH - h) / 2; }
  void draw() override {
    gfx::dim(CY, CH);
    int y = y0();
    gfx::rrect(16, y, 208, h, 14, col::SURFACE, col::BG);
    gfx::text(30, y + 24, gfx::fit(title, 180, F_MED), F_MED, col::TEXT, 0);
    for (size_t i = 0; i < lines.size(); i++) gfx::text(30, y + 54 + i * 17, lines[i], F_SMALL, col::TEXT2, 0);
    int by = y + h - 44;
    if (single) button(30, by, 180, 34, yesL, col::ACCENT);
    else { button(26, by, 90, 34, "Cancel", col::SURF2, col::TEXT); button(124, by, 90, 34, yesL, col::ACCENT); }
  }
  void onTouch(const TouchEvt& e) override {
    if (e.ph != TouchEvt::UP || !e.isTap()) return;
    int by = y0() + h - 44;
    bool okHit = single ? hit(e.x, e.y, 30, by, 180, 34) : hit(e.x, e.y, 124, by, 90, 34);
    bool noHit = !single && hit(e.x, e.y, 26, by, 90, 34);
    if (okHit) { auto f = yes; pop(); if (f) f(); }
    else if (noHit) pop();
  }
  bool onBack() override { pop(); return true; }
};
void alert(const String& t, const String& m) { push(new ConfirmScreen(t, m, nullptr, "OK", true)); }
void confirm(const String& t, const String& m, std::function<void()> y, const String& yl) { push(new ConfirmScreen(t, m, y, yl, false)); }

// ------------------------------------------------------------------ bottom-sheet menu
class MenuScreen : public Screen {
  String title; std::vector<std::pair<String, std::function<void()>>> items; int pressed = -1;
 public:
  MenuScreen(const String& t, const std::vector<std::pair<String, std::function<void()>>>& it) : title(t), items(it) { overlay = true; }
  int top() const { return CY + CH - (int)items.size() * 42 - 40; }
  void draw() override {
    gfx::dim(CY, CH);
    int y = top();
    gfx::rrect(0, y, SCR_W, CY + CH - y + 12, 16, col::SURFACE, col::BG);
    gfx::text(16, y + 20, gfx::fit(title, 208, F_SMALL), F_SMALL, col::TEXT2, 0);
    for (size_t i = 0; i < items.size(); i++) {
      int iy = y + 36 + i * 42;
      if ((int)i == pressed) fb.fillRect(0, iy, SCR_W, 42, col::SURF2);
      gfx::text(20, iy + 21, items[i].first, F_MED, col::TEXT, 0);
    }
  }
  void onTouch(const TouchEvt& e) override {
    if (e.ph == TouchEvt::DOWN) { pressed = (e.y >= top() + 36) ? (e.y - top() - 36) / 42 : -1; if (pressed >= (int)items.size()) pressed = -1; }
    else if (e.ph == TouchEvt::UP) {
      int p = pressed; pressed = -1;
      if (!e.isTap()) return;
      if (e.y < top()) { pop(); return; }
      if (p >= 0 && p < (int)items.size()) { auto f = items[p].second; pop(); if (f) f(); }
    }
  }
  bool onBack() override { pop(); return true; }
};
void menu(const String& t, const std::vector<std::pair<String, std::function<void()>>>& it) { push(new MenuScreen(t, it)); }

// ------------------------------------------------------------------ on-screen keyboard
class KeyboardScreen : public Screen {
  struct Key { String label; char code; int x, y, w, h; };
  String title, text; bool pw, multi, reveal = false; std::function<void(const String&)> done;
  int layer = 0; bool capsLock = false; uint32_t lastShift = 0; int pressed = -1; uint32_t pressT = 0, repT = 0;
  std::vector<Key> keys;
  enum { K_SHIFT = 1, K_BS, K_SYM, K_ENTER, K_SPACE, K_ABC, K_SYM2 };
  static constexpr int KB_TOP = CY + CH - 4 * 40 - 4;

  void build() {
    keys.clear();
    static const char* L0[3] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
    static const char* L1[3] = {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
    static const char* S1[3] = {"1234567890", "@#$%&-+()/", "*\"':;!?"};
    static const char* S2[3] = {"[]{}#%^*+=", "_\\|~<>$&@/", ".,?!:;-"};
    const char** R = layer == 0 ? L0 : layer == 1 ? L1 : layer == 2 ? S1 : S2;
    for (int r = 0; r < 3; r++) {
      int n = strlen(R[r]); int ox = (r == 1 && n == 9) ? 12 : (r == 2 ? 36 : 0);
      for (int i = 0; i < n; i++) keys.push_back({String(R[r][i]), R[r][i], ox + i * 24, KB_TOP + r * 40, 24, 40});
    }
    keys.push_back({layer >= 2 ? (layer == 2 ? "=\\<" : "123") : "^", layer >= 2 ? (char)K_SYM2 : (char)K_SHIFT, 0, KB_TOP + 80, 36, 40});
    keys.push_back({"<-", (char)K_BS, 204, KB_TOP + 80, 36, 40});
    keys.push_back({layer >= 2 ? "abc" : "?123", layer >= 2 ? (char)K_ABC : (char)K_SYM, 0, KB_TOP + 120, 36, 40});
    keys.push_back({",", ',', 36, KB_TOP + 120, 24, 40});
    keys.push_back({"space", (char)K_SPACE, 60, KB_TOP + 120, 96, 40});
    keys.push_back({".", '.', 156, KB_TOP + 120, 24, 40});
    keys.push_back({multi ? "Enter" : "Go", (char)K_ENTER, 180, KB_TOP + 120, 60, 40});
  }
  int keyAt(int x, int y) { for (size_t i = 0; i < keys.size(); i++) if (hit(x, y, keys[i].x, keys[i].y, keys[i].w, keys[i].h)) return i; return -1; }
  void finish() { auto f = done; String t = text; pop(); if (f) f(t); }
  void press(const Key& k) {
    switch (k.code) {
      case K_SHIFT: { uint32_t n = millis(); if (layer == 1 && n - lastShift < 400) capsLock = true; else { capsLock = false; layer = layer == 1 ? 0 : 1; } lastShift = n; if (layer == 0) capsLock = false; build(); break; }
      case K_BS: if (text.length()) text.remove(text.length() - 1); break;
      case K_SYM: layer = 2; build(); break;
      case K_SYM2: layer = layer == 2 ? 3 : 2; build(); break;
      case K_ABC: layer = 0; build(); break;
      case K_SPACE: add(' '); break;
      case K_ENTER: if (multi) add('\n'); else finish(); break;
      default: add(k.code); if (layer == 1 && !capsLock) { layer = 0; build(); }
    }
  }
  void add(char c) { if (text.length() < (multi ? 3000u : 160u)) text += c; }
 public:
  KeyboardScreen(const String& t, const String& init, std::function<void(const String&)> d, bool p, bool m) : title(t), text(init), pw(p), multi(m), done(d) { keepAwake = true; fps = 3; build(); }
  void draw() override {
    bg();
    gfx::text(12, CY + 12, gfx::fit(title, 180, F_SMALL), F_SMALL, col::TEXT2, 0);
    gfx::icon(IC_CHECK, SCR_W - 22, CY + 12, 20, col::ACCENT);
    int fh = multi ? 78 : 40; gfx::rrect(8, CY + 26, 224, fh, 10, col::SURF2, col::BG);
    String shown = text;
    if (pw && !reveal) { shown = ""; for (size_t i = 0; i < text.length(); i++) shown += '*'; }
    String cur = ((millis() / 500) & 1) ? "|" : " ";
    if (multi) {
      std::vector<String> ln; gfx::wrap(shown + cur, 204, F_SMALL, ln);
      size_t st = ln.size() > 4 ? ln.size() - 4 : 0;
      for (size_t i = st; i < ln.size(); i++) gfx::text(18, CY + 40 + (i - st) * 17, ln[i], F_SMALL, col::TEXT, 0);
    } else {
      String s = shown; bool cut = false;
      while (s.length() > 1 && gfx::textW(s + "|", F_MED) > 190) { s.remove(0, 1); cut = true; }
      gfx::text(18, CY + 46, (cut ? ".." : "") + s + cur, F_MED, col::TEXT, 0);
      if (pw) gfx::text(SCR_W - 18, CY + 46, reveal ? "hide" : "show", F_TINY, col::ACCENT, 2);
    }
    for (size_t i = 0; i < keys.size(); i++) {
      const Key& k = keys[i]; bool special = k.code > 0 && k.code < 8;
      uint16_t c = (int)i == pressed ? col::ACCENT2 : special ? col::SURFACE : col::SURF2;
      if (k.code == K_ENTER) c = (int)i == pressed ? col::ACCENT2 : col::ACCENT;
      if (k.code == K_SHIFT && layer == 1) c = capsLock ? col::ACCENT : col::ACCENT2;
      gfx::rrect(k.x + 2, k.y + 3, k.w - 4, k.h - 6, 6, c, col::BG);
      FontId f = special && k.label.length() > 1 ? F_SMALL : F_MED;
      if (k.code == K_BS) { gfx::icon(IC_BACK, k.x + k.w / 2, k.y + k.h / 2, 16, col::TEXT, c); continue; }
      gfx::text(k.x + k.w / 2, k.y + k.h / 2 + (k.label == "," || k.label == "." ? -3 : 0), k.label, f, col::TEXT, 1);
    }
  }
  void onTouch(const TouchEvt& e) override {
    if (e.ph == TouchEvt::DOWN) {
      pressed = keyAt(e.x, e.y); pressT = repT = millis();
      if (pressed < 0 && pw && hit(e.x, e.y, 150, CY + 30, 82, 32)) reveal = !reveal;
    } else if (e.ph == TouchEvt::MOVE) {
      if (keyAt(e.x, e.y) != pressed) pressed = -1;
    } else if (e.ph == TouchEvt::UP) {
      int p = pressed; pressed = -1;
      if (hit(e.x, e.y, SCR_W - 50, CY, 50, 30) && e.isTap()) { finish(); return; }
      if (p >= 0 && p == keyAt(e.x, e.y) && keys[p].code != K_BS) press(keys[p]);
      else if (p >= 0 && keys[p].code == K_BS && millis() - pressT < 450) press(keys[p]);
    }
  }
  void onTick(uint32_t) override {
    if (pressed >= 0 && pressed < (int)keys.size() && keys[pressed].code == K_BS && millis() - pressT > 450 && millis() - repT > 70) { repT = millis(); if (text.length()) text.remove(text.length() - 1); invalidate(); }
  }
};
void textInput(const String& t, const String& init, std::function<void(const String&)> d, bool pw, bool multi) { push(new KeyboardScreen(t, init, d, pw, multi)); }
}  // namespace ui
