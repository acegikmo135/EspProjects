// ESP32 (Dev Module) CSI receiver. Measures the links TX1->me and TX2->me and forwards them to the hub.
// Onboard LED (GPIO2, active high):
//   fast flicker      = starting / error
//   slow 1 Hz blink   = hears no transmitter
//   1 flash / s       = hears one transmitter
//   2 flashes / s     = hears both transmitters (normal)
//   solid ON          = hub reports a person in the room
//   fast 4 Hz blink   = hub is calibrating
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_now.h>
#include "csi_link.h"

#define LED_PIN 2
CsiLinks links;
static uint8_t BCAST[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
static volatile uint8_t present = 0, calib = 0; static volatile uint32_t lastStatus = 0;
static bool ok = false;
static uint32_t lastRoll = 0, txCount = 0;

static void onOther(const uint8_t*, const uint8_t* d, int len) {
  if (len >= (int)sizeof(StatusPkt)) {
    const StatusPkt* s = (const StatusPkt*)d;
    if (s->magic == WS_MAGIC && s->type == PKT_STATUS) { present = s->present; calib = s->calib; lastStatus = millis(); }
  }
}

static void ledTick(uint32_t now) {
  bool v = false;
  if (!ok) v = (now / 60) & 1;
  else {
    if (now - lastStatus > 3000) { present = 0; calib = 0; }
    int heard = (links.t[0].out.alive ? 1 : 0) + (links.t[1].out.alive ? 1 : 0);
    if (calib) v = (now / 125) & 1;
    else if (present) v = true;
    else if (heard == 0) v = (now % 1000) < 500;
    else if (heard == 1) v = (now % 1000) < 80;
    else { uint32_t m = now % 1000; v = (m < 80) || (m >= 200 && m < 280); }
  }
  digitalWrite(LED_PIN, v);
}

void setup() {
  pinMode(LED_PIN, OUTPUT);
  Serial.begin(115200);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_ps(WIFI_PS_NONE);
  esp_wifi_set_channel(WS_CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() == ESP_OK) {
    esp_now_peer_info_t p; memset(&p, 0, sizeof(p));
    memcpy(p.peer_addr, BCAST, 6); p.channel = WS_CHANNEL; p.ifidx = WIFI_IF_STA; p.encrypt = false;
    ok = (esp_now_add_peer(&p) == ESP_OK);
    links.begin(onOther);
  }
  Serial.printf("\nWiFiSense RX32  ready=%d  MAC %s\n", ok, WiFi.macAddress().c_str());
}

void loop() {
  uint32_t now = millis();
  if (ok && now - lastRoll >= WS_WINDOW_MS) {
    lastRoll = now;
    links.roll(now);
    StatsPkt s; s.magic = WS_MAGIC; s.type = PKT_STATS; s.rxId = 0; s.n = 2;
    for (int i = 0; i < 2; i++) {
      LinkOut& o = links.t[i].out; LinkStat& l = s.l[i];
      l.txId = i + 1; l.flags = (o.csiOk ? 1 : 0) | (o.alive ? 2 : 0) | (o.warm ? 4 : 0) | (o.haveR ? 8 : 0);
      l.csiAct = (uint16_t)constrain(o.csiAct * 1000.0f, 0.0f, 65000.0f);
      l.rssiAct = (uint16_t)constrain(o.rssiAct * 1000.0f, 0.0f, 65000.0f);
      l.rssi = (int8_t)constrain(o.rssiAvg, -127.0f, 0.0f); l.pps = o.pps;
    }
    esp_now_send(BCAST, (uint8_t*)&s, sizeof(s)); txCount++;
    FeatPkt fp; fp.magic = WS_MAGIC; fp.type = PKT_FEAT; fp.rxId = 0;
    for (int i = 0; i < 2; i++) {
      LinkOut& o = links.t[i].out; LinkFeat& f = fp.l[i];
      f.txId = i + 1; f.flags = o.haveF ? 1 : 0; f.rssi = (int8_t)constrain(o.wRssi, -127.0f, 0.0f);
      for (int g = 0; g < WS_NG; g++) { f.gd[g] = (uint8_t)constrain(o.gd[g] * 600.0f, 0.0f, 255.0f); f.gs[g] = (int8_t)constrain(o.gs[g] * 300.0f, -127.0f, 127.0f); }
      f.csiAct = (uint16_t)constrain(o.wAct * 1000.0f, 0.0f, 65000.0f); f.rssiAct = (uint16_t)constrain(o.wRssiAct * 1000.0f, 0.0f, 65000.0f);
    }
    esp_now_send(BCAST, (uint8_t*)&fp, sizeof(fp));
    static uint32_t lastLog = 0;
    if (now - lastLog > 2000) {
      lastLog = now;
      LogPkt lp; memset(&lp, 0, sizeof(lp)); lp.magic = WS_MAGIC; lp.type = PKT_LOG; lp.rxId = 0;
      snprintf(lp.text, sizeof(lp.text),
        "TX1 fps=%u csi/s=%u rssi=%d csiAct=%.3f rssiAct=%.2f warm=%d | TX2 fps=%u csi/s=%u rssi=%d csiAct=%.3f rssiAct=%.2f warm=%d | csiTotal=%u heap=%u",
        links.t[0].out.pps, links.t[0].out.cps, (int)links.t[0].out.rssiAvg, links.t[0].out.csiAct, links.t[0].out.rssiAct, links.t[0].out.warm,
        links.t[1].out.pps, links.t[1].out.cps, (int)links.t[1].out.rssiAvg, links.t[1].out.csiAct, links.t[1].out.rssiAct, links.t[1].out.warm,
        (unsigned)links.csiTotal, (unsigned)ESP.getFreeHeap());
      Serial.printf("RX32  %s\n", lp.text);
      esp_now_send(BCAST, (uint8_t*)&lp, sizeof(lp));
    }
  }
  ledTick(now);
  delay(2);
}
