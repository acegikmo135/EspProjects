#pragma once
#include <Arduino.h>
#include <vector>
#include <functional>
#include "ui.h"

struct AppEntry {
  String id, name, glyph, dir;        // dir: /apps/<id> for installed (Lua) apps
  int icon = IC_APP; uint16_t color = col::ACCENT;
  bool builtin = true;
  std::function<ui::Screen*()> make;
};

namespace apps {
using ui::hit;
std::vector<AppEntry>& all();
void init();                          // register built-in apps
void rescan();                        // (re)load installed apps from /apps on the SD partition
const AppEntry* find(const String& id);
void launch(const String& id);
ui::Screen* makeHome();
void showRecents();

// built-in app factories
ui::Screen* makeSettings();
ui::Screen* makeFiles(const String& startPath = "/");
ui::Screen* makeStore(int tab = 0);
ui::Screen* makeClock();
ui::Screen* makeWeather();
ui::Screen* makeNotes();
ui::Screen* makeCalc();
ui::Screen* makeSnake();
ui::Screen* make2048();
ui::Screen* makePhone();
ui::Screen* makeTextViewer(const String& title, const String& text);
ui::Screen* makeUpdate();
ui::Screen* makeBrowser(const String& url = "");
ui::Screen* makeLua(const String& dir);   // installed Lua app
void updatePoll();                        // one-time online firmware check, call from loop()
void clockPoll();                         // timer check, call from loop()
}
