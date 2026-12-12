#pragma once
#include "Arduino.h"
struct WiFiStub { String macAddress() { return "AA:BB:CC:DD:EE:FF"; } };
extern WiFiStub WiFi;
