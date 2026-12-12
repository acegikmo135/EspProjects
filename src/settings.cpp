#include "settings.h"
#include <Preferences.h>
#include <ArduinoJson.h>

Settings cfg;
static Preferences pf;

#define DEFAULT_STORE_URL "https://raw.githubusercontent.com/acegikmo135/EspProjects/claude/gallant-ritchie-xnvpm3/store/index.json"

void Settings::load() {
  pf.begin("emob", true);
  anim = pf.getBool("anim", true);
  lockSec = pf.getUShort("lock", 60);
  wifiOn = pf.getBool("wifi", true);
  bleOn = pf.getBool("ble", false);
  webOn = pf.getBool("web", false);
  ledOn = pf.getBool("ledon", true); ledPin = pf.getUChar("ledpin", 48); ledBright = pf.getUChar("ledbr", 20); ledEffect = pf.getUChar("ledfx", 7); ledColor = pf.getUInt("ledcol", 0x2196F3);
  autoUpd = pf.getBool("autoupd", true);
  tzAuto = pf.getBool("tzauto", true);
  tzMin = pf.getInt("tz", 0);
  use24h = pf.getBool("h24", true);
  dark = pf.getBool("dark", true); wall = pf.getUChar("wall", 0);
  tempF = pf.getBool("tempf", false);
  strictTls = pf.getBool("tls", true);
  lat = pf.getDouble("lat", 0); lon = pf.getDouble("lon", 0);
  city = pf.getString("city", "");
  webPass = pf.getString("webpw", "");
  storeUrl = pf.getString("store", DEFAULT_STORE_URL);
  devName = pf.getString("name", "ESP-Phone");
  bright = pf.getUChar("bright", 255);
  String js = pf.getString("nets", "[]");
  pf.end();
  nets.clear();
  JsonDocument d;
  if (!deserializeJson(d, js)) for (JsonObject o : d.as<JsonArray>()) nets.push_back({o["s"].as<String>(), o["p"].as<String>()});
  if (webPass.length() < 4) {                       // first boot: random web password
    webPass = String((uint32_t)(esp_random() % 900000 + 100000));
    save();
  }
}

void Settings::save() {
  pf.begin("emob", false);
  pf.putBool("anim", anim); pf.putUShort("lock", lockSec); pf.putBool("wifi", wifiOn); pf.putBool("ble", bleOn);
  pf.putBool("autoupd", autoUpd); pf.putBool("web", webOn); pf.putBool("tzauto", tzAuto); pf.putInt("tz", tzMin); pf.putBool("h24", use24h); pf.putBool("dark", dark); pf.putUChar("wall", wall);
  pf.putBool("tempf", tempF); pf.putBool("tls", strictTls); pf.putDouble("lat", lat); pf.putDouble("lon", lon);
  pf.putString("city", city); pf.putString("webpw", webPass); pf.putString("store", storeUrl);
  pf.putString("name", devName); pf.putUChar("bright", bright);
  JsonDocument d; JsonArray a = d.to<JsonArray>();
  for (auto& n : nets) { JsonObject o = a.add<JsonObject>(); o["s"] = n.ssid; o["p"] = n.pass; }
  String js; serializeJson(d, js); pf.putString("nets", js);
  pf.end();
}

void Settings::addNet(const String& ssid, const String& pass) {
  for (auto& n : nets) if (n.ssid == ssid) { n.pass = pass; save(); return; }
  nets.push_back({ssid, pass}); if (nets.size() > 8) nets.erase(nets.begin());
  save();
}
void Settings::forgetNet(const String& ssid) {
  for (size_t i = 0; i < nets.size(); i++) if (nets[i].ssid == ssid) { nets.erase(nets.begin() + i); break; }
  save();
}
const SavedNet* Settings::findNet(const String& ssid) const {
  for (auto& n : nets) if (n.ssid == ssid) return &n;
  return nullptr;
}
