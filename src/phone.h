#pragma once
#include <Arduino.h>
#include <vector>

// Phone link over Bluetooth LE (Nordic UART service). See README for the text protocol.
namespace phone {
void begin();
void loop();
void setEnabled(bool on);
bool enabled();
bool connected();
void send(const String& line);                       // to the phone (notify characteristic)
struct LogLine { String text; bool fromPhone; uint32_t t; };
std::vector<LogLine>& log();
}
