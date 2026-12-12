#pragma once
#include <Arduino.h>
#include <vector>

struct SavedNet { String ssid, pass; };

struct Settings {
  bool     anim = true;           // slide transitions
  uint16_t lockSec = 60;          // auto-lock (0 = never)
  bool     wifiOn = true;
  bool     bleOn = false;
  bool     webOn = false;
  bool     ledOn = true;          // onboard RGB LED enabled at all
  uint8_t  ledPin = 48;           // 48 (DevKitC-1 v1.0) or 38 (v1.1)
  uint8_t  ledBright = 20;        // percent
  uint8_t  ledEffect = 7;         // led::Effect (default: notifications only)
  uint32_t ledColor = 0x2196F3;
  bool     autoUpd = true;        // check for firmware updates online once after Wi-Fi connects
  bool     tzAuto = true;
  int32_t  tzMin = 0;             // minutes east of UTC (used when tzAuto == false, or as detected value)
  bool     use24h = true;
  bool     dark = true;           // iOS-style dark / light appearance
  uint8_t  wall = 0;              // wallpaper index
  bool     tempF = false;
  bool     strictTls = true;      // verify HTTPS certificates (needs correct clock)
  double   lat = 0, lon = 0;      // location for weather
  String   city;
  String   webPass;               // password for the web file manager (user: esp)
  String   storeUrl;
  String   devName = "ESP-Phone";
  uint8_t  bright = 255;          // only used if PIN_BL >= 0
  std::vector<SavedNet> nets;

  void load();
  void save();
  void addNet(const String& ssid, const String& pass);
  void forgetNet(const String& ssid);
  const SavedNet* findNet(const String& ssid) const;
};
extern Settings cfg;
