#include <algorithm>
#include <memory>
#include "apps.h"
#include "led.h"
#include "net.h"
#include "settings.h"
#include "storage.h"
#include "phone.h"
#include "ota.h"
#include "appstore.h"
#include "config.h"
#include <WiFi.h>
#include <esp_ota_ops.h>

namespace apps {
using ui::Item; using ui::ListScreen;

static Item header(const String& t) { Item i; i.kind = Item::HEADER; i.title = t; return i; }
static Item row(const String& t, const String& sub = "", const String& val = "") { Item i; i.title = t; i.sub = sub; i.value = val; return i; }
static Item navRow(const String& t, const String& sub, int icon, uint16_t c, std::function<void()> f) { Item i; i.kind = Item::NAV; i.title = t; i.sub = sub; i.icon = icon; i.iconCol = c; i.onTap = f; return i; }
static Item swRow(const String& t, const String& sub, bool on, std::function<void(bool)> f, int icon = IC_NONE, uint16_t c = col::ACCENT) { Item i; i.kind = Item::SWITCH; i.title = t; i.sub = sub; i.on = on; i.onSwitch = f; i.icon = icon; i.iconCol = c; return i; }

// ------------------------------------------------------------------ text viewer
class TextViewer : public ui::Screen {
  String title; std::vector<String> lines; ui::Scroller sc; int icon = IC_NONE; std::function<void()> act; bool tracking = false;
 public:
  TextViewer(const String& t, const String& text) : title(t) { gfx::wrap(text, 216, F_SMALL, lines); sc.maxPos = max(0, (int)lines.size() * 17 + 16 - ui::BODY_H); }
  void setAction(int ic, std::function<void()> f) { icon = ic; act = f; }
  void draw() override {
    for (size_t i = 0; i < lines.size(); i++) { int y = ui::BODY_Y + 14 + (int)(i * 17 - sc.pos); if (y > ui::BODY_Y - 10 && y < ui::CY + ui::CH + 10) gfx::text(12, y, lines[i], F_SMALL, col::TEXT, 0); }
    ui::appBar(title, icon);
  }
  void onTouch(const TouchEvt& e) override {
    if (e.ph == TouchEvt::DOWN) { sc.down(e.y); tracking = true; }
    else if (e.ph == TouchEvt::MOVE) sc.move(e.y);
    else if (e.ph == TouchEvt::UP) { sc.up(); if (e.isTap() && icon && ui::inActionBtn(e.x, e.y) && act) act(); }
  }
  void onTick(uint32_t) override { if (sc.update()) ui::invalidate(); }
};
ui::Screen* makeTextViewer(const String& title, const String& text) { return new TextViewer(title, text); }

// ------------------------------------------------------------------ Wi-Fi
static ui::Screen* makeWifi() {
  auto* l = new ListScreen("Wi-Fi");
  l->actionIcon = IC_SYNC;
  auto st = std::make_shared<int>(0);          // last seen scan status / connection signature
  l->onAction = [l] { net::scanStart(); l->refresh(); };
  l->rebuild = [](ListScreen& s) {
    s.items.push_back(swRow("Wi-Fi", net::wifiOn() ? (net::connected() ? "Connected" : net::connecting() ? "Connecting..." : "Not connected") : "Off", net::wifiOn(), [&s](bool on) { net::setWifi(on); if (on) net::scanStart(); s.refresh(); }, IC_WIFI));
    if (!net::wifiOn()) return;
    if (net::connected()) {
      Item c = row(net::ssid(), "IP " + net::ip() + "   " + String(net::rssi()) + " dBm"); c.icon = IC_CHECK; c.iconCol = col::GOOD;
      String ss = net::ssid();
      c.onTap = [ss] { ui::menu(ss, {{"Disconnect", [] { net::disconnect(); }}, {"Forget network", [ss] { cfg.forgetNet(ss); net::disconnect(); }}}); };
      s.items.push_back(c);
    }
    int sc = net::scanStatus();
    s.items.push_back(header(sc == -2 ? "Scanning..." : "Available networks"));
    if (net::scanResults().empty() && sc != -2) { Item e = row("No networks found", "Tap the refresh button to scan again"); s.items.push_back(e); }
    for (auto& ap : net::scanResults()) {
      if (net::connected() && ap.ssid == net::ssid()) continue;
      bool saved = cfg.findNet(ap.ssid) != nullptr;
      Item it = row(ap.ssid, String(saved ? "Saved - " : "") + (ap.open ? "Open" : "Secured") + "   " + String(ap.rssi) + " dBm");
      it.icon = ap.open ? IC_WIFI : IC_LOCK; it.iconCol = ap.rssi > -65 ? RGB(10, 132, 255) : RGB(142, 142, 147); it.kind = Item::NAV;
      String id = ap.ssid; bool open = ap.open;
      it.onTap = [id, saved, open] {
        if (saved) { const SavedNet* n = cfg.findNet(id); ui::menu(id, {{"Connect", [n] { if (n) net::connect(n->ssid, n->pass, false); }}, {"Forget", [id] { cfg.forgetNet(id); }}}); }
        else if (open) net::connect(id, "", true);
        else ui::textInput("Password for " + id, "", [id](const String& pw) { net::connect(id, pw, true); ui::toast("Connecting..."); }, true);
      };
      s.items.push_back(it);
    }
    for (auto& n : cfg.nets) {                       // saved but not in range
      bool seen = false; for (auto& ap : net::scanResults()) if (ap.ssid == n.ssid) seen = true;
      if (seen || (net::connected() && n.ssid == net::ssid())) continue;
      Item it = row(n.ssid, "Saved - out of range"); it.icon = IC_WIFI; it.iconCol = RGB(142, 142, 147);
      String id = n.ssid; it.onTap = [id] { ui::menu(id, {{"Forget", [id] { cfg.forgetNet(id); }}}); };
      s.items.push_back(it);
    }
  };
  l->ticker = [l, st](uint32_t) {
    static uint32_t t0 = 0; if (millis() - t0 < 600) return; t0 = millis();
    int sig = net::scanStatus() * 7 + net::connected() * 3 + net::connecting() + (int)cfg.nets.size() * 13;
    if (sig != *st) { *st = sig; l->refresh(); }
  };
  net::scanStart();
  return l;
}

// ------------------------------------------------------------------ date & time
static ui::Screen* makeTimeSettings() {
  auto* l = new ListScreen("Date & time");
  l->rebuild = [l](ListScreen& s) {
    s.items.push_back(swRow("Automatic time zone", "Detected from your IP address", cfg.tzAuto, [l](bool on) { cfg.tzAuto = on; cfg.save(); if (on) net::geoLocate(); l->refresh(); }, IC_TIME, col::ACCENT2));
    char tz[24]; snprintf(tz, sizeof tz, "UTC%+d:%02d", cfg.tzMin / 60, abs(cfg.tzMin % 60));
    Item z = row("Time zone", cfg.tzAuto ? "Automatic" : "Tap to change", tz); z.kind = Item::NAV;
    z.onTap = [l] {
      if (cfg.tzAuto) { ui::toast("Turn off automatic time zone first"); return; }
      static const struct { int m; const char* n; } Z[] = {{-480, "UTC-08:00 Pacific"}, {-420, "UTC-07:00 Mountain"}, {-360, "UTC-06:00 Central"}, {-300, "UTC-05:00 Eastern"}, {-180, "UTC-03:00 Brasilia"},
        {0, "UTC+00:00 London / UTC"}, {60, "UTC+01:00 Paris / Berlin"}, {120, "UTC+02:00 Athens / Cairo"}, {180, "UTC+03:00 Moscow / Riyadh"}, {240, "UTC+04:00 Dubai"}, {300, "UTC+05:00 Karachi"},
        {330, "UTC+05:30 India"}, {345, "UTC+05:45 Nepal"}, {360, "UTC+06:00 Dhaka"}, {420, "UTC+07:00 Bangkok"}, {480, "UTC+08:00 Singapore / China"}, {540, "UTC+09:00 Tokyo / Seoul"}, {600, "UTC+10:00 Sydney"}, {720, "UTC+12:00 Auckland"}};
      auto* pick = new ListScreen("Time zone");
      pick->rebuild = [l](ListScreen& s) { for (auto& z : Z) { Item it = row(z.n); it.on = cfg.tzMin == z.m; if (it.on) it.value = "*"; int m = z.m; it.onTap = [m, l] { cfg.tzMin = m; cfg.save(); net::applyTz(); ui::pop(); l->refresh(); }; s.items.push_back(it); } };
      ui::push(pick);
    };
    s.items.push_back(z);
    s.items.push_back(swRow("24-hour clock", "", cfg.use24h, [](bool on) { cfg.use24h = on; cfg.save(); }));
    s.items.push_back(swRow("Fahrenheit", "Weather temperature unit", cfg.tempF, [](bool on) { cfg.tempF = on; cfg.save(); }));
    Item n = row("Current time", net::timeValid() ? net::clockStr(true) + "  " + net::dateStr() : "Not synchronised yet");
    s.items.push_back(n);
    Item sync = row("Synchronise now", "Uses NTP over Wi-Fi"); sync.kind = Item::BUTTON; sync.onTap = [l] { if (!net::connected()) ui::toast("Not connected to Wi-Fi"); else { net::applyTz(); ui::toast("Syncing..."); } l->refresh(); };
    s.items.push_back(sync);
  };
  return l;
}

// ------------------------------------------------------------------ storage
static ui::Screen* makeStorage() {
  auto* l = new ListScreen("Storage");
  l->rebuild = [l](ListScreen& s) {
    Item st = row("SD card", storage::stateText()); st.icon = IC_SD; st.iconCol = storage::ready() ? col::GOOD : col::BAD; s.items.push_back(st);
    if (storage::ready()) {
      s.items.push_back(row("Partition", String(SD_PART_LABEL) + "  (" + storage::how() + ")", storage::fsType()));
      s.items.push_back(row("Partition size", "", storage::humanSize((uint64_t)storage::partMB() * 1048576)));
      s.items.push_back(row("Whole card", "Never touched except the partition above", storage::humanSize((uint64_t)storage::cardMB() * 1048576)));
      Item fr = row("Free space", "Tap to calculate", ""); fr.kind = Item::BUTTON;
      fr.onTap = [l] { ui::busyBegin("Reading file system", false); ui::busyUpdate("Counting free clusters..."); uint64_t f = storage::freeBytes(); ui::busyEnd(); ui::toast(storage::humanSize(f) + " free of " + storage::humanSize(storage::totalBytes())); };
      s.items.push_back(fr);
    } else {
      Item h = row("How to prepare the card", "Make a FAT32/exFAT partition and set its label (or GPT name) to " SD_PART_LABEL ". Other partitions are ignored."); h.sub = "Label the partition " SD_PART_LABEL; s.items.push_back(h);
    }
    Item rm = row("Mount / retry"); rm.kind = Item::BUTTON; rm.onTap = [l] { ui::busyBegin("Mounting SD", false); ui::busyUpdate("Looking for " SD_PART_LABEL); bool ok = storage::begin(); ui::busyEnd(); if (ok) rescan(); ui::toast(storage::stateText()); l->refresh(); };
    s.items.push_back(rm);
  };
  return l;
}

// ------------------------------------------------------------------ about
static ui::Screen* makeAbout() {
  auto* l = new ListScreen("About");
  l->rebuild = [](ListScreen& s) {
    char b[48];
    s.items.push_back(row(FW_NAME, "Mini smartphone for ESP32-S3", FW_VERSION));
    snprintf(b, sizeof b, "%s rev %d, %d core(s)", ESP.getChipModel(), ESP.getChipRevision(), ESP.getChipCores()); s.items.push_back(row("Chip", b));
    snprintf(b, sizeof b, "%u MHz", (unsigned)getCpuFrequencyMhz()); s.items.push_back(row("CPU", "", b));
    s.items.push_back(row("Flash", "", storage::humanSize(ESP.getFlashChipSize())));
    snprintf(b, sizeof b, "%s free of %s", storage::humanSize(ESP.getFreePsram()).c_str(), storage::humanSize(ESP.getPsramSize()).c_str()); s.items.push_back(row("PSRAM", b));
    snprintf(b, sizeof b, "%s free", storage::humanSize(ESP.getFreeHeap()).c_str()); s.items.push_back(row("Memory", b));
    s.items.push_back(row("Running slot", "", ota::runningPartition()));
    s.items.push_back(row("Wi-Fi MAC", WiFi.macAddress()));
    s.items.push_back(row("IP address", "", net::ip()));
    snprintf(b, sizeof b, "%lud %02lu:%02lu:%02lu", millis() / 86400000UL, (millis() / 3600000UL) % 24, (millis() / 60000UL) % 60, (millis() / 1000UL) % 60); s.items.push_back(row("Uptime", "", b));
    snprintf(b, sizeof b, "%.1f C", temperatureRead()); s.items.push_back(row("Chip temperature", "", b));
  };
  l->ticker = [l](uint32_t) { static uint32_t t0 = 0; if (millis() - t0 > 1000) { t0 = millis(); l->refresh(); } };
  return l;
}

// ------------------------------------------------------------------ updates (OTA)
static void flashDone(bool ok, const String& err) {
  if (ok) ui::confirm("Update installed", "Restart now to run the new firmware?", [] { delay(200); ESP.restart(); }, "Restart");
  else ui::alert("Update failed", err);
}
static void doOtaUrl(const ota::Info& info) {
  ui::busyBegin("Downloading update");
  String err; bool ok = ota::fromUrl(info, [&](size_t d, size_t t) { char b[40]; snprintf(b, sizeof b, "%u / %u KB", (unsigned)(d / 1024), (unsigned)(t / 1024)); return ui::busyUpdate(b, t ? (int)(d * 100 / t) : -1); }, err);
  ui::busyEnd(); flashDone(ok, err);
}
static void doOtaFile(const String& path) {
  ui::busyBegin("Installing update");
  String err; bool ok = ota::fromFile(path, [&](size_t d, size_t t) { return ui::busyUpdate(storage::baseName(path), (int)(d * 100 / t)); }, err);
  ui::busyEnd(); flashDone(ok, err);
}
void otaFromSdFile(const String& path) { ui::confirm("Install firmware?", storage::baseName(path) + " will replace the current firmware. Keep power connected.", [path] { doOtaFile(path); }, "Install"); }

// Once per boot, ~20 s after Wi-Fi connects: look for a newer firmware.json and post a notification.
void updatePoll() {
  static uint32_t since = 0; static bool done = false;
  if (done || !cfg.autoUpd) return;
  if (!net::connected()) { since = 0; return; }
  if (!since) { since = millis(); return; }
  if (millis() - since < 20000) return;
  done = true;
  ota::Info info; String err;
  if (ota::check(info, err) && info.num > FW_VERSION_NUM) ui::notify("System update", "Version " + info.version + " available", "Settings > System update > Check online");
}

ui::Screen* makeUpdate() {
  auto* l = new ListScreen("System update");
  l->rebuild = [l](ListScreen& s) {
    Item v = row("Current version", String("Running from slot ") + ota::runningPartition(), FW_VERSION); v.icon = IC_INFO; s.items.push_back(v);
    Item chk = row("Check online", "Looks for firmware.json next to the store index"); chk.kind = Item::NAV; chk.icon = IC_UPDATE; chk.iconCol = col::ACCENT2;
    chk.onTap = [] {
      if (!net::connected()) { ui::toast("Connect to Wi-Fi first"); return; }
      ui::busyBegin("Checking for updates", false); ui::busyUpdate(ota::manifestUrl());
      ota::Info info; String err; bool ok = ota::check(info, err); ui::busyEnd();
      if (!ok) { ui::alert("Update check failed", err); return; }
      if (info.num > FW_VERSION_NUM) ui::confirm("Version " + info.version + " available", info.notes + "\nDownload and install now? Keep the device powered.", [info] { doOtaUrl(info); }, "Install");
      else ui::alert("Up to date", "You are running the latest version (" FW_VERSION ").");
    };
    s.items.push_back(chk);
    s.items.push_back(swRow("Auto-check online", "Notify when a new version exists", cfg.autoUpd, [](bool on) { cfg.autoUpd = on; cfg.save(); }, IC_UPDATE, col::ACCENT2));
    s.items.push_back(header("From SD card"));
    std::vector<storage::DirEntry> es; std::vector<String> bins;
    if (storage::listDir("/update", es)) for (auto& e : es) if (!e.isDir && e.name.endsWith(".bin")) bins.push_back("/update/" + e.name);
    if (storage::exists("/firmware.bin")) bins.push_back("/firmware.bin");
    if (!storage::ready()) s.items.push_back(row("SD card not mounted"));
    else if (bins.empty()) s.items.push_back(row("No firmware found", "Copy the OTA .bin to /update/ on the " SD_PART_LABEL " partition"));
    for (auto& p : bins) { Item it = row(storage::baseName(p), storage::humanSize(storage::fileSize(p))); it.icon = IC_FILE; it.kind = Item::NAV; it.onTap = [p] { otaFromSdFile(p); }; s.items.push_back(it); }
    s.items.push_back(header("From a computer"));
    Item w = row("Web uploader", net::connected() ? "http://" + net::ip() + "/  (user: esp)" : "Connect to Wi-Fi, enable Web files in the quick panel"); s.items.push_back(w);
  };
  return l;
}

// ------------------------------------------------------------------ onboard RGB LED
static ui::Screen* makeLed() {
  auto* l = new ListScreen("RGB LED");
  l->rebuild = [l](ListScreen& s) {
    s.items.push_back(swRow("Enable LED", "Turn the onboard RGB LED completely off", cfg.ledOn, [l](bool on) { cfg.ledOn = on; cfg.save(); led::applyConfig(); l->refresh(); }, IC_APP, RGB(255, 143, 0)));
    if (!cfg.ledOn) return;
    Item fx = row("Effect", "", led::effectNames[cfg.ledEffect < led::FX_COUNT ? cfg.ledEffect : 0]); fx.kind = Item::NAV; fx.icon = IC_ANIM; fx.iconCol = RGB(171, 71, 188);
    fx.onTap = [l] { std::vector<std::pair<String, std::function<void()>>> m;
      for (int i = 0; i < led::FX_COUNT; i++) m.push_back({led::effectNames[i], [i, l] { cfg.ledEffect = i; cfg.save(); led::applyConfig(); l->refresh(); }});
      ui::menu("LED effect", m); };
    s.items.push_back(fx);
    static const struct { const char* n; uint32_t c; } cols[] = {{"Blue", 0x2196F3}, {"Red", 0xF44336}, {"Green", 0x4CAF50}, {"Orange", 0xFF9800}, {"Purple", 0x9C27B0}, {"Cyan", 0x00BCD4}, {"Pink", 0xFF4081}, {"White", 0xFFFFFF}};
    String cn = "Custom"; for (auto& c : cols) if (c.c == cfg.ledColor) cn = c.n;
    Item cl = row("Colour", "Used by Solid, Breathe and Blink", cn); cl.kind = Item::NAV; cl.icon = IC_BOLT; cl.iconCol = RGB((cfg.ledColor >> 16) & 255, (cfg.ledColor >> 8) & 255, cfg.ledColor & 255);
    cl.onTap = [l] { std::vector<std::pair<String, std::function<void()>>> m;
      for (auto& c : cols) { uint32_t v = c.c; m.push_back({c.n, [v, l] { cfg.ledColor = v; cfg.save(); l->refresh(); }}); } ui::menu("LED colour", m); };
    s.items.push_back(cl);
    Item br = row("Brightness", "", String(cfg.ledBright) + "%"); br.kind = Item::NAV; br.icon = IC_INFO; br.iconCol = RGB(255, 193, 7);
    br.onTap = [l] { std::vector<std::pair<String, std::function<void()>>> m;
      for (int v : {5, 10, 20, 40, 70, 100}) m.push_back({String(v) + "%", [v, l] { cfg.ledBright = v; cfg.save(); l->refresh(); }}); ui::menu("LED brightness", m); };
    s.items.push_back(br);
    Item pn = row("LED pin", "GPIO48 on most boards, GPIO38 on some", "GPIO" + String(cfg.ledPin)); pn.kind = Item::NAV; pn.icon = IC_INFO; pn.iconCol = col::SURF2;
    pn.onTap = [l] { std::vector<std::pair<String, std::function<void()>>> m;
      for (int v : {48, 38}) m.push_back({"GPIO" + String(v), [v, l] { cfg.ledPin = v; cfg.save(); led::applyConfig(); l->refresh(); }}); ui::menu("LED pin", m); };
    s.items.push_back(pn);
    s.items.push_back(header("Apps can also drive the LED (Torch, Morse, Reaction, Pomodoro, Color Lab)"));
  };
  return l;
}

// ------------------------------------------------------------------ settings root
ui::Screen* makeSettings() {
  auto* l = new ListScreen("Settings");
  l->rebuild = [l](ListScreen& s) {
    s.items.push_back(header("Connectivity"));
    s.items.push_back(navRow("Wi-Fi", net::wifiOn() ? (net::connected() ? net::ssid() : "Not connected") : "Off", IC_WIFI, RGB(10, 132, 255), [] { ui::push(makeWifi()); }));
    s.items.push_back(swRow("Bluetooth", phone::enabled() ? (phone::connected() ? "Phone connected" : "Visible as " + cfg.devName) : "Off", phone::enabled(), [l](bool on) { phone::setEnabled(on); l->refresh(); }, IC_BT, RGB(10, 132, 255)));
    s.items.push_back(swRow("Web file manager", cfg.webOn ? (net::connected() ? net::ip() : "Waiting for Wi-Fi") : "Upload files, apps and firmware from a PC", cfg.webOn,
                            [l](bool on) { cfg.webOn = on; cfg.save(); if (!on) net::webStop(); l->refresh(); }, IC_WEB, RGB(48, 176, 199)));
    if (cfg.webOn) {
      Item wi = row("Web login details", "", net::connected() ? "Show" : "No Wi-Fi"); wi.kind = Item::NAV; wi.icon = IC_WEB; wi.iconCol = RGB(0, 150, 136);
      wi.onTap = [] { if (!net::connected()) { ui::alert("Web file manager", "Connect to Wi-Fi first."); return; }
        auto* d = new ListScreen("Web login");
        d->rebuild = [](ListScreen& x) {
          x.items.push_back(header("Open this in a browser on the same Wi-Fi"));
          Item a = row("Address", "http://" + net::ip()); a.icon = IC_WEB; x.items.push_back(a);
          Item u = row("User", "esp"); u.icon = IC_INFO; x.items.push_back(u);
          Item pw = row("Password", cfg.webPass); pw.icon = IC_LOCK; x.items.push_back(pw);
        };
        ui::push(d); };
      s.items.push_back(wi);
    }
    s.items.push_back(header("Appearance"));
    s.items.push_back(swRow("Dark mode", "iOS-style dark or light look", cfg.dark, [l](bool on) { cfg.dark = on; cfg.save(); gfx::setTheme(on); l->refresh(); }, IC_MOON, RGB(94, 92, 230)));
    Item wp = row("Wallpaper", "Home and lock screen", gfx::wallpaperName(cfg.wall)); wp.kind = Item::NAV; wp.icon = IC_IMAGE; wp.iconCol = RGB(255, 55, 95);
    wp.onTap = [l] { std::vector<std::pair<String, std::function<void()>>> m;
      for (int i = 0; i < gfx::WALLPAPERS; i++) { int w = i; m.push_back({gfx::wallpaperName(i), [w, l] { cfg.wall = w; gfx::wallpaper = w; cfg.save(); l->refresh(); }}); } ui::menu("Wallpaper", m); };
    s.items.push_back(wp);
    s.items.push_back(header("Device"));
    s.items.push_back(navRow("RGB LED", cfg.ledOn ? led::effectNames[cfg.ledEffect < led::FX_COUNT ? cfg.ledEffect : 0] : "Disabled", IC_BULB, RGB(255, 159, 10), [] { ui::push(makeLed()); }));
    s.items.push_back(swRow("Animations", "Slide transitions", cfg.anim, [](bool on) { cfg.anim = on; cfg.save(); }, IC_ANIM, RGB(191, 90, 242)));
    String lk = cfg.lockSec == 0 ? "Never" : cfg.lockSec < 60 ? String(cfg.lockSec) + " seconds" : String(cfg.lockSec / 60) + " min";
    Item al = row("Auto-lock", "", lk); al.kind = Item::NAV; al.icon = IC_LOCK; al.iconCol = RGB(142, 142, 147);
    al.onTap = [l] { std::vector<std::pair<String, std::function<void()>>> m; const struct { const char* n; int s; } o[] = {{"15 seconds", 15}, {"30 seconds", 30}, {"1 minute", 60}, {"2 minutes", 120}, {"5 minutes", 300}, {"Never", 0}};
      for (auto& x : o) { int sec = x.s; m.push_back({x.n, [sec, l] { cfg.lockSec = sec; cfg.save(); l->refresh(); }}); } ui::menu("Auto-lock after", m); };
    s.items.push_back(al);
    s.items.push_back(navRow("Date & time", net::timeValid() ? net::clockStr() : "Not set", IC_TIME, RGB(48, 209, 88), [] { ui::push(makeTimeSettings()); }));
    s.items.push_back(navRow("Storage", storage::stateText(), IC_SD, RGB(255, 159, 10), [] { ui::push(makeStorage()); }));
    Item nm = row("Device name", cfg.devName); nm.kind = Item::NAV; nm.icon = IC_PHONE; nm.iconCol = RGB(63, 81, 181);
    nm.onTap = [l] { ui::textInput("Device name", cfg.devName, [l](const String& t) { if (t.length()) { cfg.devName = t; cfg.save(); ui::toast("Name applies after Bluetooth restart"); l->refresh(); } }); };
    s.items.push_back(nm);
    s.items.push_back(header("Apps & system"));
    Item su = row("App Store address", cfg.storeUrl); su.kind = Item::NAV; su.icon = IC_STORE; su.iconCol = RGB(30, 136, 229);
    su.onTap = [l] { ui::textInput("App Store index URL", cfg.storeUrl, [l](const String& t) { if (t.startsWith("http")) { cfg.storeUrl = t; cfg.save(); l->refresh(); } else ui::toast("URL must start with http"); }, false, true); };
    s.items.push_back(su);
    s.items.push_back(swRow("Verify HTTPS certificates", "Recommended. Needs the clock to be set", cfg.strictTls, [](bool on) { cfg.strictTls = on; cfg.save(); }, IC_LOCK, RGB(48, 209, 88)));
    s.items.push_back(navRow("System update", String("Version ") + FW_VERSION, IC_UPDATE, RGB(191, 90, 242), [] { ui::push(makeUpdate()); }));
    s.items.push_back(navRow("About", "Hardware and memory", IC_INFO, RGB(142, 142, 147), [] { ui::push(makeAbout()); }));
  };
  l->ticker = [l](uint32_t) { static uint32_t t0 = 0; if (millis() - t0 > 1500) { t0 = millis(); l->refresh(); } };
  return l;
}
}  // namespace apps
