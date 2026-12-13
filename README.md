# ESP Mobile — a "mini phone" for ESP32-S3 N16R8 + ILI9341/XPT2046

## Flash (prebuilt, merged image)

```bash
python -m esptool --chip esp32s3 --port COM6 --baud 921600 write_flash -z 0x0 release/esp-mobile-v2.1.0-merged.bin
```

`release/esp-mobile-v2.1.0-merged.bin` contains bootloader + partition table + app (16 MB layout, two 6.25 MB OTA slots).
`release/firmware-ota.bin` is the app-only image for OTA updates. OTA from GitHub: Settings -> Update checks `store/firmware.json` next to the store index URL.

> Status: compiled and logic-tested on a host (partition finder, Lua apps/sandbox), **not yet run on real hardware**.
> If something misbehaves on your board, open the serial monitor at 115200 and report the log.

## Wiring
Display + touch (unchanged):
| Signal | GPIO | | Signal | GPIO |
|---|---|---|---|---|
| TFT CS | 4 | | Touch CS | 17 |
| RST | 5 | | Touch IRQ | 18 |
| DC | 6 | | SCK (TFT+touch) | 15 |
| MOSI (TFT+touch) | 7 | | MISO (TFT+touch) | 16 |

SD card module - **its own separate SPI bus** (does not touch the display lines):
| SD module | GPIO |
|---|---|
| CS | **10** |
| MOSI | **11** |
| SCK | **12** |
| MISO | **13** |
| VCC | 5V |
| GND | GND |

GPIO35/36/37 (PSRAM) and 26-32 (flash) are never used.

## SD card
Create a partition (~30 GB, FAT32 or exFAT) and name it **ESP-SDC** (GPT partition name or filesystem volume label). The firmware wraps the card in a block device clamped to that partition: it never mounts or writes to any other partition. (To find the right one it only *reads* other partitions' boot sector/root directory for the label.) No partition named ESP-SDC → SD stays unmounted.

Folders on the card: `/apps/<id>/` installed apps, `/install/` drop `.app` files here to install, `/update/*.bin` firmware for OTA, `/notes`, etc.

## Look & feel (v2.0)
iOS-inspired UI: continuous-corner "squircle" shapes everywhere, Inter fonts (SIL OFL 1.1, rasterised by `tools/gen_font.py`), dark and light themes
(Settings -> Appearance), four calm gradient wallpapers, home screen with glass widget + dock, control-centre style pull-down shade, big-clock lock screen,
action sheets, alerts, iOS keyboard, parallax slide transitions.
`tools/sim_build.sh` builds a host-side simulator (real UI sources, stubbed hardware) that renders screenshots from a script - see `sim/sim_main.cpp` and `tools/sim_view.py`.

## v2.1 additions
- **Glide typing**: on the on-screen keyboard, drag a finger across letters; the best word is inserted and 3 suggestions appear above the keys (tap to swap). 7000-word dictionary (`tools/gen_dict.py`, matcher tested by `tools/test_glide.cpp`).
- **Browser** (dock): text-only HTML browser with links, headings, lists, history (back button), address/search entry (DuckDuckGo). No JavaScript, CSS or images.
- **Icons**: Material Symbols (Apache-2.0) downloaded at build time by `tools/gen_icons.py` and baked in as masks.
- Wi-Fi scan retries + cached results; swipe-up unlock is more forgiving.

## Using it
- Home: swipe left/right for pages. Bottom nav: back / home / recents. Pull down from the top for quick tiles and notifications.
- BOOT button: short press = lock/unlock (backlight is hard-wired so lock screen blanks the UI), long press = home.
- Built-in apps: Settings, Wi-Fi, Date & time (NTP + geo-IP timezone), Files, Notes, Clock/Stopwatch/Timer, Weather, Calculator, Phone Link, Snake, 2048, Store, Update, Storage, About.
- Web file manager + OTA upload: enable in Settings; user `esp`, password shown on screen.

## Phone link (BLE)
Nordic UART service (6E400001-B5A3-F393-E0A9-E50E24DCCA9E). Use any "nRF Connect"/serial BLE app and send text lines:
`N|title|body` notification · `T|epoch|tzMinutes` set time · `PING` → `PONG` · `INFO` · anything else shows as a message.

## App store & apps
Apps are Lua 5.4 files (`.app`). Header: `--@id --@name --@version --@author --@desc --@glyph --@color`. Multi-file bundles: `ESPAPP1\n` then `@file <name> <len>\n<bytes>\n` (see `tools/pack_app.py`).
Callbacks: `init, draw, touch(phase,x,y), tick(ms), back, exit`. Modules: `gfx`, `app`, `time`, `net`, `fs` (sandboxed to the app's data dir), `led` (`led.set(r,g,b)`, `led.off()`, `led.release()` - onboard RGB LED, released when the app exits), `sys`. Examples in `store/src/`.
Install: copy to `/install/` on the SD card, or open the Store app (Wi-Fi). Online installs verify SHA-256 from `store/index.json`.
Build the store: `python3 tools/build_store.py`. The default store URL (Settings → Store) points at this repo's branch; change it after merging.

## Building
`pio run` (PlatformIO, espressif32 6.9.0). Tests: `python3 tools/test_partfinder.py`, `python3 tools/test_lua_apps.py`.

## Onboard RGB LED
Settings -> RGB LED: enable/disable completely, effect (solid, breathe, rainbow, police, fire, blink, notifications-only), colour, brightness, pin (GPIO48 default, GPIO38 on some boards). Notifications flash it orange when enabled.
