# WiFi Sense - room presence + approximate location from Wi-Fi disturbances

Four boards, one room. Two ESP8266 send ESP-NOW "probe" frames at 40 Hz; an ESP32 and an ESP32-S3 receive them and read the
**CSI** (channel state information, per-subcarrier amplitude) and RSSI of every frame. A person moving through a link changes it.
The ESP32-S3 (hub) fuses the 4 links, estimates where the disturbance is, and serves a **3D web UI** from its own Wi-Fi access point.

| Board | Role | Firmware | LED |
|---|---|---|---|
| ESP8266 #1 | TX1 - transmitter at corner A | `wifisense-tx1-esp8266-v1.0.0.bin` | onboard GPIO2 |
| ESP8266 #2 | TX2 - transmitter at corner B | `wifisense-tx2-esp8266-v1.0.0.bin` | onboard GPIO2 |
| ESP32 Dev Module | RX - CSI receiver at corner C (opposite TX1) | `wifisense-rx-esp32-v3.0.0-merged.bin` | onboard GPIO2 |
| ESP32-S3 N16R8 | HUB - receiver at corner D (opposite TX2), AP, web UI | `wifisense-hub-s3-v3.2.0-merged.bin` | RGB LED GPIO48 |

## Flash

```bash
python -m esptool --chip esp32s3 --baud 921600 write_flash -z 0x0 release/wifisense-hub-s3-v3.2.0-merged.bin
python -m esptool --chip esp32   --baud 921600 write_flash -z 0x0 release/wifisense-rx-esp32-v3.0.0-merged.bin
python -m esptool --chip esp8266 --baud 460800 write_flash 0x0 release/wifisense-tx1-esp8266-v1.0.0.bin
python -m esptool --chip esp8266 --baud 460800 write_flash 0x0 release/wifisense-tx2-esp8266-v1.0.0.bin
```
Later hub updates can be uploaded from the web UI (Settings -> `wifisense-hub-s3-v3.2.0-ota.bin`).

## Place (seen from above)
```
 HUB (0,0) ----------------- RX (W,0)
     |  \                    /  |
     |    \   crossing     /    |
     |      \ diagonals  /      |
 TX1 (0,D) ----------------- TX2 (W,D)
```
x goes right, y goes down. Links: TX1->RX and TX2->HUB are the diagonals, TX1->HUB and TX2->RX the left/right sides.
Boards ~1 m high with a clear line across the room. The firmware ships prefilled for a 2.33 m square room; change it in Settings.

## Use
1. Power all boards. Join Wi-Fi **WiFiSense** (password `sense1234`, change it in Settings), open **http://192.168.4.1**.
2. Wait until all nodes are online and 'warming' disappears, **leave the room**, press **Calibrate** (32 s). The trigger level is learned from that empty-room noise.
2b. (Recommended) **Learn positions**: Settings -> Learn positions, stand on each numbered spot and shuffle slowly for 8 s. Position accuracy improves a lot because it uses real measurements from your room.
3. Walk in: the status turns red, the person marker/heat map follows you; the trail shows recent movement.

Everything is on channel 1 (`WS_CHANNEL` in `common/protocol.h`); the hub AP is fixed to it so all boards stay aligned. The hub has no internet; three.js is embedded.

## LED meaning
* **ESP8266 TX**: fast flicker = error; 1 short flash/s = transmitting; solid = person detected; 4 Hz blink = calibrating.
* **ESP32 RX**: slow 1 Hz blink = hears no TX; 1 flash/s = hears one TX; 2 flashes/s = hears both; solid / 4 Hz as above.
* **S3 RGB**: blue blink boot; red flicker = radio error; green heartbeat = OK; solid red = person; yellow 4 Hz = calibrating; magenta N flashes = N nodes offline.
  Brightness / pin (48 or 38) / off in Settings.

## Settings explained (hub v1.1)
| Setting | Meaning | Typical |
|---|---|---|
| Room W x D | The rectangle the 4 boards form (m): W = TX1-TX2 distance, D = TX1-HUB distance. Only inside it counts as "the zone". | measure it |
| Node positions | Board coordinates from corner A. TX1 (0,0), TX2 (W,0), RX (W,D), HUB (0,D). | as layout |
| Sensitivity | Size of change that counts as a person. Lower = fewer false alarms. | 0.6-1.5 (1.0) |
| Zone strictness | Reject disturbances not explained by someone inside the rectangle -> "Activity outside zone". | 0.3-0.7 (0.5) |
| Link width | Width of the sensitive band around each link (metres of extra path). Not the board distance. | 0.25-0.8 (0.45) |
| Position smoothing | Heat-map blend per update. Lower = steadier but laggy. | 0.15-0.3 (0.25) |
| Hold time | Seconds "person" stays after last movement. | 4-15 |

Calibration (v1.1): 32 s, robust statistics (median/MAD/95th percentile) per link, a quality tag per link (good / noisy / unstable),
detection is disabled until you calibrate, and the baseline slowly follows drift while the room is quiet.
Detection needs >=4 of the last 8 windows (1.6 s) over threshold on >=2 links (or one very strong link), so single spikes are ignored.

## AI model (record -> train -> upload)
The hub has a guided **recorder** (AI tab), a NumPy **trainer** (`train/train.py`) and an on-device **neural network**. You record your own room
(empty / outside / numbered spots), train on a PC, upload `model.bin`, and detection + position then come from the network. See `train/README.md`.

## Honest limits
* Expect roughly **1-1.5 m** accuracy at best (synthetic test: ~0.6 m mean error with ideal links), **one person**, a room up to ~5x5 m.
  Presence / movement is far more reliable than exact position. Detection is motion-based: someone standing perfectly still fades out after several seconds.
* CSI from the **ESP8266 frames is unverified**: CSI exists only for OFDM frames and the ESP8266 must send at an OFDM rate (the firmware requests 24 Mbps).
  If a receiver cannot get CSI it automatically falls back to RSSI (shown as `RSSI` on the Links tab) - still works for presence, less precise.
* Calibrate when the room is empty; thresholds (Sensitivity) and link width are tunable.
* **Privacy**: this senses people through walls-ish. Use it only in your own space and with the knowledge and consent of everyone who is there.

## Build
`pio run` in this folder builds all four. `tools/build_web.sh` regenerates the gzip'd UI; `tools/test_locate.cpp` is a host test of the localiser.

## LED strip (optional, 8 x WS2812B on the hub)

Wiring (hub = ESP32-S3):

| Strip | Hub board |
|---|---|
| DIN | GPIO4 through a 330 ohm resistor |
| 5V | 5V pin |
| GND | GND |

A 1000 uF capacitor across 5V/GND next to the strip helps. At the default 25 % brightness the strip draws well under 150 mA. Strip pin, brightness, mode and left/right flip are in Settings (the pin needs a reboot).

Left 4 LEDs = hub receiver (TX1>HUB, TX2>HUB), right 4 LEDs = RX receiver (TX1>RX, TX2>RX). Each side is a bar growing from the outer edge towards the middle.

| Strip mode | Bar means |
|---|---|
| Presence strength (default) | Green, yellow-green, orange, red: how close the strongest link on that side is to the detection threshold. Full bar = detected. Bright = person present, dim = no person |
| Radio signal strength | 1 to 4 LEDs from the weaker link's RSSI: red (-85), orange (-75), yellow (-65), green (-55 or better). Use it to place the boards |

Blinking side = status: red fast flicker (hub radio error), magenta blink (RX offline), red slow blink (that receiver hears no transmitter), yellow fast (calibrating), cyan (learning positions), purple (recording), orange slow (no baseline: press Calibrate), blue slow (warming up). Idle and healthy: the outer LED of each side does a green heartbeat.

## Android app (v2.0.0, Flutter, arm64)

`release/wifisense-app-v2.0.0-arm64.apk` - Apple-style interface (continuous squircle corners, glass materials, spring motion):
live 3D room, always-on raw heat map (also when nobody is detected), AI belief and dwell maps, per-link signals with CSI bars,
calibration/tuning/LED controls, hub page, firmware update from the phone, and **Auto connect** (keeps trying to join the hub Wi-Fi).
Needs hub firmware v3.2.0 (`GET /api/raw`). Source in `app_flutter/` (Flutter + a small Kotlin Wi-Fi channel; three.js scene in `assets/scene`).
Build: `cd app_flutter && flutter build apk --release --target-platform android-arm64`. Create your own signing key first:
`keytool -genkeypair -keystore app_flutter/android/signing/wifisense-release.jks -alias wifisense -keyalg RSA -keysize 2048 -validity 10000`
and a git-ignored `app_flutter/android/key.properties` (storeFile, storePassword, keyAlias, keyPassword).
