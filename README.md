# ESP Mobile — a "mini phone" for ESP32-S3 N16R8 + ILI9341/XPT2046

## Flash (prebuilt, merged image)

```bash
python -m esptool --chip esp32s3 --port COM6 --baud 921600 write_flash -z 0x0 release/esp-mobile-v1.0.0-merged.bin
```

`release/esp-mobile-v1.0.0-merged.bin` contains bootloader + partition table + app (16 MB layout, two 6.25 MB OTA slots).
`release/firmware-ota.bin` is the app-only image for OTA updates.

> Status: compiled and logic-tested on a host (partition finder, Lua apps/sandbox), **not yet run on real hardware**.
> If something misbehaves on your board, open the serial monitor at 115200 and report the log.

## Wiring (unchanged from your setup)
| Signal | GPIO | | Signal | GPIO |
|---|---|---|---|---|
| TFT CS | 4 | | Touch CS | 17 |
| RST | 5 | | Touch IRQ | 18 |
| DC | 6 | | **SD CS** | **8** |
| MOSI | 7 | | SCK | 15 |
| MISO | 16 | | VCC / LED | 5V / 3V3 |

The SD module shares SCK/MOSI/MISO with the display and touch; only its CS (GPIO8) is separate. GPIO35/36/37 are never used.
Caveat: some cheap SD modules do not tri-state MISO when CS is high; if the display/touch misbehave with the card inserted, use a module with a 74LVC125 buffer that does.

## SD card
Create a partition (~30 GB, FAT32 or exFAT) and name it **ESP-SDC** (GPT partition name or filesystem volume label). The firmware wraps the card in a block device clamped to that partition: it never mounts or writes to any other partition. (To find the right one it only *reads* other partitions' boot sector/root directory for the label.) No partition named ESP-SDC → SD stays unmounted.

Folders on the card: `/apps/<id>/` installed apps, `/install/` drop `.app` files here to install, `/update/*.bin` firmware for OTA, `/notes`, etc.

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
Callbacks: `init, draw, touch(phase,x,y), tick(ms), back, exit`. Modules: `gfx`, `app`, `time`, `net`, `fs` (sandboxed to the app's data dir), `sys`. Examples in `store/src/`.
Install: copy to `/install/` on the SD card, or open the Store app (Wi-Fi). Online installs verify SHA-256 from `store/index.json`.
Build the store: `python3 tools/build_store.py`. The default store URL (Settings → Store) points at this repo's branch; change it after merging.

## Building
`pio run` (PlatformIO, espressif32 6.9.0). Tests: `python3 tools/test_partfinder.py`, `python3 tools/test_lua_apps.py`.
