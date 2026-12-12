#pragma once
#include <Arduino.h>
#include <vector>
#include <functional>
#include <utility>
#include "gfx.h"
#include "input.h"
#include "icons.h"

namespace ui {
constexpr int SB_H = 20, NAV_H = 24, CY = SB_H, CH = SCR_H - SB_H - NAV_H, BAR_H = 40;
constexpr int BODY_Y = CY + BAR_H, BODY_H = CH - BAR_H;

struct Scroller {
  float pos = 0, vel = 0, maxPos = 0;
  bool dragging = false; int lastY = 0; uint32_t lastT = 0;
  void down(int y) { dragging = true; lastY = y; vel = 0; lastT = millis(); }
  void move(int y) { if (!dragging) return; uint32_t n = millis(); float d = lastY - y; pos += d; if (n > lastT) vel = 0.6f * vel + 0.4f * (d / (n - lastT)) * 16.0f; lastY = y; lastT = n; clampSoft(); }
  void up() { dragging = false; if (millis() - lastT > 80) vel = 0; }
  void clampSoft() { if (pos < -30) pos = -30; if (pos > maxPos + 30) pos = maxPos + 30; }
  bool update() {   // returns true while animating
    bool moving = false;
    if (!dragging) {
      if (fabsf(vel) > 0.3f) { pos += vel; vel *= 0.92f; moving = true; } else vel = 0;
      if (pos < 0) { pos *= 0.6f; if (pos > -0.5f) pos = 0; moving = true; }
      if (pos > maxPos) { pos = maxPos + (pos - maxPos) * 0.6f; if (pos - maxPos < 0.5f) pos = maxPos; moving = true; }
    }
    return moving;
  }
};

class Screen {
 public:
  virtual ~Screen() {}
  virtual void onEnter() {}
  virtual void onLeave() {}
  virtual void draw() = 0;                         // draw into the content area
  virtual void onTouch(const TouchEvt&) {}
  virtual void onTick(uint32_t dtMs) {}
  virtual bool onBack() { return false; }          // true = handled (don't pop)
  virtual bool wallpaper() const { return false; } // true: the framework paints the wallpaper behind this screen (home)
  bool overlay = false;                            // dialogs: draw on top of the screen below
  bool keepAwake = false;                          // never auto-lock while on top
  int  fps = 0;                                    // continuous redraw rate (0 = only when invalidated)
};

// ---- navigation
void push(Screen* s);
void pop();
void replaceTop(Screen* s);
void goHome();
Screen* top();
int  depth();
void invalidate();
bool back();

// ---- framework
extern std::function<void()> onRecents;   // set by the launcher: opens the recent-apps list
void begin(Screen* home);
void run();                      // one iteration; call from loop()
void pump();                     // render a frame from inside blocking code (downloads etc.)

// ---- feedback / dialogs
void toast(const String& s, uint32_t ms = 2200);
void alert(const String& title, const String& msg);
void confirm(const String& title, const String& msg, std::function<void()> yes, const String& yesLabel = "OK");
void menu(const String& title, const std::vector<std::pair<String, std::function<void()>>>& items);
void textInput(const String& title, const String& init, std::function<void(const String&)> done, bool password = false, bool multiline = false);
void busyBegin(const String& title, bool cancellable = true);
bool busyUpdate(const String& text, int pct = -1);   // false when the user pressed Cancel
void busyEnd();

// ---- notifications / lock
struct Notif { String app, title, body; uint32_t t; };
std::vector<Notif>& notifs();
void notify(const String& app, const String& title, const String& body);
void lock();
void unlock();
bool locked();

// ---- drawing helpers for screens
void bg(uint16_t c = col::BG);
void appBar(const String& title, int actionIcon = IC_NONE, bool actionActive = true, bool line = false);   // iOS navigation bar: back chevron, centred title, action
bool inActionBtn(int x, int y);                       // hit test for app-bar action
void sw(int x, int y, bool on);                       // switch widget (x,y = top-left, 46x28)
void button(int x, int y, int w, int h, const String& label, uint16_t c = col::ACCENT, uint16_t tc = col::WHITE, FontId f = F_SEMI);
void progress(int x, int y, int w, int h, int pct, uint16_t c = col::ACCENT);
void card(int x, int y, int w, int h, uint16_t c = col::SURFACE);
void appIcon(int cx, int cy, int r, int icon, uint16_t color, const String& glyph = "", uint16_t bgc = col::BG);   // squircle app icon, 2r x 2r
inline bool hit(int px, int py, int x, int y, int w, int h) { return px >= x && px < x + w && py >= y && py < y + h; }

// ---- generic settings-style list
struct Item {
  enum Kind { PLAIN, NAV, SWITCH, HEADER, BUTTON } kind = PLAIN;
  String title, sub, value, glyph; int icon = IC_NONE; uint16_t iconCol = col::ACCENT; bool on = false;
  uint16_t titleCol = col::TEXT;
  std::function<void()> onTap; std::function<void(bool)> onSwitch; std::function<void()> onLong;
};
class ListScreen : public Screen {
 public:
  String title; std::vector<Item> items; Scroller sc; int rowH = 46; String emptyText = "Nothing here";
  int actionIcon = IC_NONE; std::function<void()> onAction;
  std::function<void(ListScreen&)> rebuild;           // repopulate `items`
  std::function<void(uint32_t)> ticker;               // optional per-frame callback
  std::function<bool()> backHook;
  explicit ListScreen(const String& t) : title(t) {}
  void refresh();
  void onEnter() override { refresh(); }
  void draw() override;
  void onTouch(const TouchEvt& e) override;
  void onTick(uint32_t dt) override;
  bool onBack() override { return backHook ? backHook() : false; }
 private:
  struct Pos { int y, h; };                           // per item, in content coordinates (relative to the top of the list)
  struct Card { int first, last, y0, y1; };           // one inset-grouped section
  std::vector<Pos> pos; std::vector<Card> cards; int totalH = 0;
  int pressed = -1; uint32_t downT = 0; bool longDone = false; int marq = 0; int rowAt(int y);
  void layout();
};
}
