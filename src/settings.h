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
  bool     autoUpd = true;        // check for firmware updates online once after Wi-Fi connects
  bool     tzAuto = true;
  int32_t  tzMin = 0;             // minutes east of UTC (used when tzAuto == false, or as detected value)
  bool     use24h = true;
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
