#pragma once
// Host-only stand-in for the reset record of the ESP8266 SDK.
enum { REASON_WDT_RST = 1, REASON_EXCEPTION_RST = 2, REASON_SOFT_WDT_RST = 3 };
struct rst_info { unsigned reason, epc1, excvaddr; };

// The Wi-Fi that the chip keeps in its own memory. A test sets hostChipWifi.
#include <stdint.h>
struct station_config { uint8_t ssid[32]; uint8_t password[64]; };
inline station_config hostChipWifi{};
inline bool wifi_station_get_config_default(station_config* to) { *to = hostChipWifi; return true; }
inline bool wifi_station_set_config(station_config* from) { hostChipWifi = *from; return true; }
