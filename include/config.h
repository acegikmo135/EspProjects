#pragma once
// ============================================================================
//  ESP Mobile - board configuration (matches the wiring you gave; do not change)
// ============================================================================
#define FW_NAME      "ESP Mobile"
#define FW_VERSION   "1.0.3"
#define FW_VERSION_NUM 10003          // major*10000 + minor*100 + patch

// Display + touch (TFT_eSPI pins are set in platformio.ini build_flags)
#define PIN_TFT_CS    4
#define PIN_TFT_RST   5
#define PIN_TFT_DC    6
#define PIN_SPI_MOSI  7
#define PIN_SPI_SCK   15
#define PIN_SPI_MISO  16
#define PIN_TOUCH_CS  17
#define PIN_TOUCH_IRQ 18

// SD card module on its own SPI bus (GPIO10-13)
#define PIN_SD_CS     10      // SD card has its OWN SPI bus (FSPI) - does not share the display/touch lines
#define PIN_SD_MOSI   11
#define PIN_SD_SCK    12
#define PIN_SD_MISO   13
#define SD_SPI_MHZ    12      // lower this (e.g. 8) if the SD card is unreliable on long wires

// Backlight is hard-wired to 3V3. If you later wire LED to a GPIO, set it here (PWM brightness appears in Settings)
#define PIN_BL        -1

// BOOT button on the dev board: short press = lock / wake, long press = home
#define PIN_BOOT      0

// Touch calibration (raw range ~200..3900, X mirrored, axes not swapped)
#define TOUCH_Z_MIN   400
#define TOUCH_RAW_LO  200
#define TOUCH_RAW_HI  3900

// The ONLY partition the firmware is allowed to mount on the SD card
#define SD_PART_LABEL "ESP-SDC"

#define SCR_W 240
#define SCR_H 320
