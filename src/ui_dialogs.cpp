#include "ui.h"

namespace ui {

// ------------------------------------------------------------------ confirm / alert (iOS style)
class ConfirmScreen : public Screen {
  String title, msg, yesL; std::function<void()> yes; bool single; std::vector<String> lines; int h = 0; int pressed = -1;
  static constexpr int AX = 36, AW = 168;
 public:
  ConfirmScreen(const String& t, const String& m, std::function<void()> y, const String& yl, bool s) : title(t), msg(m), yesL(yl), yes(y), single(s) { overlay = true; }
  void onEnter() override { gfx::wrap(msg, AW - 24, F_TINY, lines); if (lines.size() > 8) lines.resize(8); h = 22 + 22 + (int)lines.size() * 15 + 16 + 44; }
  int y0() const { return CY + (CH - h) / 2; }
  void draw() override {
    gfx::dim(CY, CH);
    int y = y0();
    gfx::shadow(AX, y, AW, h, 16, 10, 90);
    gfx::squircle(AX, y, AW, h, 16, col::SURFACE);
    gfx::text(AX + AW / 2, y + 24, gfx::fit(title, AW - 20, F_SEMI), F_SEMI, col::TEXT, 1);
    for (size_t i = 0; i < lines.size(); i++) gfx::text(AX + AW / 2, y + 46 + i * 15, lines[i], F_TINY, col::TEXT, 1);
    int by = y + h - 44;
    gfx::fill(AX, by, AW, 1, col::SEP);
    if (single) {
      if (pressed == 1) { gfx::clip(by + 1, y + h); gfx::squircle(AX, y, AW, h, 16, col::SURF2); gfx::unclip(); gfx::fill(AX, by, AW, 1, col::SEP); }
      gfx::text(AX + AW / 2, by + 23, yesL, F_SEMI, col::ACCENT, 1);
    } else {
      gfx::fill(AX + AW / 2, by, 1, 44, col::SEP);
      gfx::text(AX + AW / 4, by + 23, "Cancel", F_SMALL, col::ACCENT, 1);
      gfx::text(AX + AW * 3 / 4, by + 23, yesL, F_SEMI, col::ACCENT, 1);
    }
  }
  void onTouch(const TouchEvt& e) override {
    int by = y0() + h - 44;
    if (e.ph == TouchEvt::DOWN) { pressed = e.y >= by ? 1 : -1; return; }
    if (e.ph != TouchEvt::UP) return;
    pressed = -1;
    if (!e.isTap()) return;
    bool inRow = e.y >= by && e.y < by + 44 && e.x >= AX && e.x < AX + AW;
    if (!inRow) return;
    bool okHit = single || e.x >= AX + AW / 2;
    if (okHit) { auto f = yes; pop(); if (f) f(); }
    else pop();
  }
  bool onBack() override { pop(); return true; }
};
void alert(const String& t, const String& m) { push(new ConfirmScreen(t, m, nullptr, "OK", true)); }
void confirm(const String& t, const String& m, std::function<void()> y, const String& yl) { push(new ConfirmScreen(t, m, y, yl, false)); }

// ------------------------------------------------------------------ action sheet
class MenuScreen : public Screen {
  String title; std::vector<std::pair<String, std::function<void()>>> items; int pressed = -1;
  static constexpr int RH = 46;
 public:
  MenuScreen(const String& t, const std::vector<std::pair<String, std::function<void()>>>& it) : title(t), items(it) { overlay = true; }
  int hdr() const { return title.length() ? 30 : 0; }
  int cardH() const { return hdr() + (int)items.size() * RH; }
  int cardY() const { return CY + CH - 8 - RH - 8 - cardH(); }
  int cancelY() const { return CY + CH - 8 - RH; }
  void draw() override {
    gfx::dim(CY, CH);
    int y = cardY();
    gfx::squircle(8, y, 224, cardH(), 14, col::SURFACE);
    if (hdr()) { gfx::text(120, y + 15, gfx::fit(title, 200, F_TINY), F_TINY, col::TEXT2, 1); gfx::fill(8, y + hdr() - 1, 224, 1, col::SEP); }
    for (size_t i = 0; i < items.size(); i++) {
      int iy = y + hdr() + i * RH;
      if ((int)i == pressed) { gfx::clip(iy, iy + RH - 1); gfx::squircle(8, y, 224, cardH(), 14, col::SURF2); gfx::unclip(); }
      gfx::text(120, iy + RH / 2, items[i].first, F_MED, col::ACCENT, 1);
      if (i + 1 < items.size()) gfx::fill(8, iy + RH - 1, 224, 1, col::SEP);
    }
    gfx::squircle(8, cancelY(), 224, RH, 14, pressed == 99 ? col::SURF2 : col::SURFACE);
    gfx::text(120, cancelY() + RH / 2, "Cancel", F_MED, col::ACCENT, 1);
  }
  void onTouch(const TouchEvt& e) override {
    if (e.ph == TouchEvt::DOWN) {
      pressed = -1;
      if (e.y >= cancelY()) pressed = 99;
      else if (e.y >= cardY() + hdr() && e.y < cardY() + cardH()) pressed = (e.y - cardY() - hdr()) / RH;
    } else if (e.ph == TouchEvt::UP) {
      int p = pressed; pressed = -1;
      if (!e.isTap()) return;
      if (e.y < cardY() || p == 99) { pop(); return; }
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
    bool dk = gfx::isDark();
    gfx::text(14, CY + 14, gfx::fit(title, 160, F_SEMI), F_SEMI, col::TEXT, 0);
    gfx::text(SCR_W - 14, CY + 14, "Done", F_SEMI, col::ACCENT, 2);
    int fh = multi ? 78 : 40; gfx::squircle(10, CY + 28, 220, fh, 11, col::SURFACE);
    String shown = text;
    if (pw && !reveal) { shown = ""; for (size_t i = 0; i < text.length(); i++) shown += '*'; }
    String cur = ((millis() / 500) & 1) ? "|" : " ";
    if (multi) {
      std::vector<String> ln; gfx::wrap(shown + cur, 204, F_SMALL, ln);
      size_t st = ln.size() > 4 ? ln.size() - 4 : 0;
      for (size_t i = st; i < ln.size(); i++) gfx::text(20, CY + 44 + (i - st) * 17, ln[i], F_SMALL, col::TEXT, 0);
    } else {
      String s = shown; bool cut = false;
      while (s.length() > 1 && gfx::textW(s + "|", F_MED) > 190) { s.remove(0, 1); cut = true; }
      gfx::text(20, CY + 48, (cut ? ".." : "") + s + cur, F_MED, col::TEXT, 0);
      if (pw) gfx::text(SCR_W - 20, CY + 48, reveal ? "hide" : "show", F_TINY, col::ACCENT, 2);
    }
    gfx::fill(0, KB_TOP - 4, SCR_W, SCR_H - KB_TOP + 4, dk ? RGB(34, 34, 36) : RGB(209, 212, 218));
    for (size_t i = 0; i < keys.size(); i++) {
      const Key& k = keys[i]; bool special = k.code > 0 && k.code < 8 && k.code != K_SPACE;
      bool pr = (int)i == pressed;
      uint16_t letter = dk ? RGB(92, 92, 96) : col::WHITE, spec = dk ? RGB(58, 58, 62) : RGB(172, 177, 186);
      uint16_t c = special ? spec : letter;
      if (pr) c = special ? letter : spec;
      uint16_t fg = col::TEXT;
      if (k.code == K_ENTER) { c = pr ? col::ACCENT2 : col::ACCENT; fg = col::WHITE; }
      if (k.code == K_SHIFT && layer == 1) { c = capsLock ? col::ACCENT : col::WHITE; fg = capsLock ? col::WHITE : RGB(20, 20, 24); }
      if (!dk && !special) gfx::squircle(k.x + 2, k.y + 4, k.w - 4, k.h - 6, 7, RGB(140, 144, 150));
      gfx::squircle(k.x + 2, k.y + 3, k.w - 4, k.h - 6, 7, c);
      int cx = k.x + k.w / 2, cy = k.y + k.h / 2;
      if (k.code == K_BS) { gfx::icon(IC_BACK, cx, cy, 16, fg, c); continue; }
      if (k.code == K_SHIFT) { gfx::icon(IC_CHEV_UP, cx, cy, 16, fg, c); continue; }
      FontId f = (k.label.length() > 1) ? F_SMALL : F_MED;
      if (k.code == K_ENTER) f = F_SEMI;
      gfx::text(cx, cy + (k.label == "," || k.label == "." ? -3 : 0), k.label, f, fg, 1);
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
      if (hit(e.x, e.y, SCR_W - 70, CY, 70, 30) && e.isTap()) { finish(); return; }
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
