#include "phone.h"
#include "ui.h"
#include "net.h"
#include "settings.h"
#include "config.h"
#include <NimBLEDevice.h>
#include <sys/time.h>

#define NUS_SVC "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_RX  "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"   // phone -> device (write)
#define NUS_TX  "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"   // device -> phone (notify)

namespace phone {
static bool on = false;
static volatile bool conn = false;
static NimBLEServer* server = nullptr;
static NimBLECharacteristic* tx = nullptr;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static String inbox;                       // filled by the BLE task, drained by loop()
static std::vector<LogLine> lg;
static uint32_t lastRx = 0;
static String partial;

class SrvCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer*, ble_gap_conn_desc*) override { conn = true; }
  void onDisconnect(NimBLEServer* s) override { conn = false; s->startAdvertising(); }
};
class RxCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c) override {
    std::string v = c->getValue();
    portENTER_CRITICAL(&mux); if (inbox.length() < 2048) inbox.concat(v.c_str(), v.length()); portEXIT_CRITICAL(&mux);
  }
};
static SrvCb srvCb; static RxCb rxCb;

std::vector<LogLine>& log() { return lg; }
bool enabled() { return on; }
bool connected() { return on && conn; }

static void addLog(const String& t, bool fromPhone) { lg.push_back({t, fromPhone, millis()}); if (lg.size() > 40) lg.erase(lg.begin()); ui::invalidate(); }

void setEnabled(bool e) {
  if (e == on) return;
  if (e) {
    NimBLEDevice::init(cfg.devName.c_str());
    NimBLEDevice::setPower(ESP_PWR_LVL_P3);
    server = NimBLEDevice::createServer(); server->setCallbacks(&srvCb);
    NimBLEService* s = server->createService(NUS_SVC);
    tx = s->createCharacteristic(NUS_TX, NIMBLE_PROPERTY::NOTIFY);
    NimBLECharacteristic* rx = s->createCharacteristic(NUS_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
    rx->setCallbacks(&rxCb);
    s->start();
    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(NUS_SVC); adv->setScanResponse(true); adv->start();
    on = true;
  } else {
    NimBLEDevice::deinit(true); server = nullptr; tx = nullptr; on = false; conn = false;
  }
  cfg.bleOn = e; cfg.save(); ui::invalidate();
}
void begin() { if (cfg.bleOn) setEnabled(true); }

void send(const String& line) {
  if (!connected() || !tx) { ui::toast("Phone not connected"); return; }
  String s = line + "\n";
  for (size_t i = 0; i < s.length(); i += 20) { tx->setValue((const uint8_t*)s.c_str() + i, min<size_t>(20, s.length() - i)); tx->notify(); delay(8); }
  addLog(line, false);
}

static void handleLine(String l) {
  l.trim(); if (!l.length()) return;
  addLog(l, true);
  auto field = [&](int n) -> String {          // split on '|'
    int s = 0; for (int i = 0; i < n; i++) { s = l.indexOf('|', s); if (s < 0) return ""; s++; }
    int e = l.indexOf('|', s); return e < 0 ? l.substring(s) : l.substring(s, e);
  };
  String cmd = l.indexOf('|') > 0 ? field(0) : ""; cmd.toUpperCase();
  if (cmd == "N" || cmd == "NOTIFY") {
    String rest = l.substring(l.indexOf('|') + 1); int b = rest.indexOf('|');
    ui::notify("Phone", b < 0 ? rest : rest.substring(0, b), b < 0 ? "" : rest.substring(b + 1));
  } else if (cmd == "T" || cmd == "TIME") {
    time_t t = (time_t)field(1).toInt();
    if (t > 1700000000) { struct timeval tv = {t, 0}; settimeofday(&tv, nullptr); }
    String tz = field(2); if (tz.length() && cfg.tzAuto) { cfg.tzMin = tz.toInt(); cfg.save(); }
    ui::toast("Time set from phone");
  } else if (l.equalsIgnoreCase("PING")) send("PONG");
  else if (l.equalsIgnoreCase("INFO")) send(String("INFO|") + cfg.devName + "|" FW_VERSION "|" + String(ESP.getFreeHeap()) + "|" + net::ip());
  else ui::notify("Phone", "Message", l);
}

void loop() {
  if (!on) return;
  String chunk;
  portENTER_CRITICAL(&mux); if (inbox.length()) { chunk = inbox; inbox = ""; } portEXIT_CRITICAL(&mux);
  if (chunk.length()) { partial += chunk; lastRx = millis(); }
  int nl;
  while ((nl = partial.indexOf('\n')) >= 0) { String l = partial.substring(0, nl); partial.remove(0, nl + 1); handleLine(l); }
  if (partial.length() && millis() - lastRx > 400) { handleLine(partial); partial = ""; }   // writers that don't send a newline
}
}  // namespace phone
