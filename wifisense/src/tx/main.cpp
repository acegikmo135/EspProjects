// ESP8266 transmitter: broadcasts ESP-NOW probe frames ~40 Hz. Build with -DTX_ID=1 or 2.
// Onboard LED (GPIO2, active low):
//   fast flicker     = starting / ESP-NOW error
//   1 short flash/s  = transmitting normally
//   solid ON         = hub reports a person in the room
//   fast 4 Hz blink  = hub is calibrating (keep the room empty)
#include <Arduino.h>
#include <ESP8266WiFi.h>
extern "C" {
#include <espnow.h>
#include <user_interface.h>
}
#include "protocol.h"

#ifndef TX_ID
#define TX_ID 1
#endif
#define LED_PIN 2
static uint8_t BCAST[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
static uint32_t seq = 0, lastTx = 0, sendFail = 0, sendOk = 0;
static volatile uint8_t present = 0, calib = 0;
static uint32_t lastStatus = 0;
static bool espnowOk = false;

static void onSent(uint8_t*, uint8_t st) { if (st == 0) sendOk++; else sendFail++; }
static void onRecv(uint8_t*, uint8_t* d, uint8_t len) {
  if (len >= sizeof(StatusPkt)) {
    StatusPkt* s = (StatusPkt*)d;
    if (s->magic == WS_MAGIC && s->type == PKT_STATUS) { present = s->present; calib = s->calib; lastStatus = millis(); }
  }
}

static void led(bool on) { digitalWrite(LED_PIN, on ? LOW : HIGH); }

static void ledTick(uint32_t now) {
  if (!espnowOk) { led((now / 60) & 1); return; }
  if (now - lastStatus > 3000) { present = 0; calib = 0; }
  if (calib) { led((now / 125) & 1); return; }
  if (present) { led(true); return; }
  led((now % 1000) < 60);                   // heartbeat
}

void setup() {
  pinMode(LED_PIN, OUTPUT); led(false);
  Serial.begin(115200);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  wifi_set_channel(WS_CHANNEL);
  wifi_set_phy_mode(PHY_MODE_11G);          // OFDM rates so the receivers can extract CSI
  wifi_set_user_fixed_rate(FIXED_RATE_MASK_ALL, PHY_RATE_24);
  if (TX_ID == 2) delay(12);                // phase-shift TX2 vs TX1
  uint32_t t0 = millis();
  while (millis() - t0 < 600) { led(((millis() - t0) / 60) & 1); delay(5); }
  if (esp_now_init() == 0) {
    esp_now_set_self_role(ESP_NOW_ROLE_COMBO);
    esp_now_register_send_cb(onSent);
    esp_now_register_recv_cb(onRecv);
    espnowOk = (esp_now_add_peer(BCAST, ESP_NOW_ROLE_COMBO, WS_CHANNEL, NULL, 0) == 0);
  }
  Serial.printf("\nWiFiSense TX%d  ESP-NOW %s  MAC %s\n", TX_ID, espnowOk ? "OK" : "FAILED", WiFi.macAddress().c_str());
}

void loop() {
  uint32_t now = millis();
  const uint32_t period = 1000 / WS_PROBE_HZ;
  // TX2 is phase-shifted by half a period so the two transmitters rarely collide
  if (espnowOk && (now - lastTx >= period)) {
    lastTx = now - ((now - lastTx) % period);
    ProbePkt p = { WS_MAGIC, PKT_PROBE, (uint8_t)TX_ID, seq++ };
    esp_now_send(BCAST, (uint8_t*)&p, sizeof(p));
  }
  ledTick(now);
  static uint32_t lastLog = 0;
  if (now - lastLog > 5000) { lastLog = now; Serial.printf("TX%d sent ok=%u fail=%u present=%u calib=%u\n", TX_ID, sendOk, sendFail, present, calib); }
  delay(1);
}
