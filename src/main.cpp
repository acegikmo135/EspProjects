// ESP Mobile - a mini smartphone OS for ESP32-S3 (N16R8) + ILI9341 touch display + SD module
#include <Arduino.h>
#include "config.h"
#include "gfx.h"
#include "input.h"
#include "ui.h"
#include "led.h"
#include "storage.h"
#include "settings.h"
#include "net.h"
#include "phone.h"
#include "apps.h"

SET_LOOP_TASK_STACK_SIZE(64 * 1024);   // Lua + UI recursion headroom (default 8 KB is too small)

static void splash(const char* msg) {
  gfx::fb.fillSprite(col::BG);
  gfx::icon(IC_PHONE, SCR_W / 2, 120, 64, col::ACCENT, col::BG);
  gfx::text(SCR_W / 2, 176, FW_NAME, F_BIG, col::TEXT, 1);
  gfx::text(SCR_W / 2, 204, "v" FW_VERSION, F_SMALL, col::TEXT2, 1);
  gfx::text(SCR_W / 2, 280, msg, F_SMALL, col::TEXT2, 1);
  gfx::dirtyAll(); gfx::flush();
}

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.printf("\n%s %s  heap=%u psram=%u\n", FW_NAME, FW_VERSION, ESP.getFreeHeap(), ESP.getPsramSize());
  cfg.load();
  led::begin();
  if (!gfx::begin()) {
    Serial.println("Framebuffer allocation failed (is PSRAM enabled?)");
    gfx::tft.fillScreen(TFT_RED); gfx::tft.setTextColor(TFT_WHITE, TFT_RED);
    gfx::tft.drawString("PSRAM not found", 10, 120, 4); gfx::tft.drawString("Need ESP32-S3 N16R8 (octal PSRAM)", 10, 160, 2);
    while (true) delay(1000);
  }
  gfx::wallpaper = cfg.wall; gfx::setTheme(cfg.dark);
  input::begin();
  splash("Starting...");
  splash("Mounting SD card");
  bool sd = storage::begin();                 // must come after gfx::begin(): shares the display's SPI bus
  Serial.printf("SD: %s\n", storage::stateText().c_str());
  splash("Starting network");
  net::toastCb = [](const String& m) { ui::toast(m); };
  net::uploadedCb = [](const String& p) { ui::notify("Web upload", storage::baseName(p), p); };
  net::begin();
  phone::begin();
  apps::init();
  storage::onMount = [] { apps::rescan(); };
  ui::onRecents = [] { apps::showRecents(); };
  ui::begin(apps::makeHome());
  if (!sd) ui::toast(storage::stateText(), 4000);
}

void loop() {
  net::loop();
  phone::loop();
  led::loop();
  apps::clockPoll();
  apps::updatePoll();
  ui::run();
  delay(1);
}
