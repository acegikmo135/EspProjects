// Shared wire protocol for all four boards (ESP-NOW, fixed channel).
#pragma once
#include <stdint.h>

#define WS_CHANNEL        1        // every board + the hub's AP live on this channel
#define WS_MAGIC          0x5753   // 'WS'
#define WS_PROBE_HZ       40       // probe frames per second per transmitter
#define WS_WINDOW_MS      200      // feature window length

enum : uint8_t { PKT_PROBE = 1, PKT_STATS = 2, PKT_STATUS = 3, PKT_LOG = 4 };

// Node indices (also used by the web UI)
enum : uint8_t { NODE_TX1 = 0, NODE_TX2 = 1, NODE_RX32 = 2, NODE_HUB = 3, NODE_COUNT = 4 };

#pragma pack(push, 1)
// TX -> everyone (broadcast)
struct ProbePkt {
  uint16_t magic;   // WS_MAGIC
  uint8_t  type;    // PKT_PROBE
  uint8_t  txId;    // 1 or 2
  uint32_t seq;
};

// per-link features measured by a receiver
struct LinkStat {
  uint8_t  txId;      // 1 / 2
  uint8_t  flags;     // bit0: CSI usable, bit1: alive, bit2: warmed up, bit3: enough RSSI frames
  uint16_t csiAct;    // CSI activity  x1000
  uint16_t rssiAct;   // RSSI activity x1000 (mean |rssi-ema| in dB)
  int8_t   rssi;      // average RSSI dBm
  uint8_t  pps;       // frames / s heard from that transmitter
};

// RX32 -> hub (broadcast), every window
struct StatsPkt {
  uint16_t magic;
  uint8_t  type;      // PKT_STATS
  uint8_t  rxId;      // 0 = ESP32 receiver
  uint8_t  n;         // number of LinkStat entries (<=2)
  LinkStat l[2];
};

// hub -> everyone (broadcast) every 500 ms, drives remote LEDs
struct StatusPkt {
  uint16_t magic;
  uint8_t  type;      // PKT_STATUS
  uint8_t  present;   // person detected
  uint8_t  calib;     // calibrating
  uint8_t  online;    // bit mask of nodes the hub can hear
};
// RX32 -> hub: one line of its serial log (shown on the web page)
struct LogPkt {
  uint16_t magic;
  uint8_t  type;      // PKT_LOG
  uint8_t  rxId;
  char     text[200];
};
#pragma pack(pop)
