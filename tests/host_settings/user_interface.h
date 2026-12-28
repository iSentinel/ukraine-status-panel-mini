#pragma once
// Host-only stand-in for the reset record of the ESP8266 SDK.
enum { REASON_WDT_RST = 1, REASON_EXCEPTION_RST = 2, REASON_SOFT_WDT_RST = 3 };
struct rst_info { unsigned reason, epc1, excvaddr; };

// The Wi-Fi that the chip keeps in its own memory. A test sets hostChipWifi.
#include <stdint.h>
struct station_config { uint8_t ssid[32]; uint8_t password[64]; };
inline station_config hostChipWifi{};
inline int hostChipWifiBadReads = 0;       // so many of the next reads fail
inline bool wifi_station_get_config_default(station_config* to) {
  if (hostChipWifiBadReads > 0) return --hostChipWifiBadReads, false;
  *to = hostChipWifi;
  return true;
}
inline int hostChipWifiWrites = 0;         // how often a network was saved
inline bool hostChipWifiFails = false;     // true: saving fails
inline bool wifi_station_set_config(station_config* from) {
  ++hostChipWifiWrites;
  if (hostChipWifiFails) return false;
  hostChipWifi = *from;
  return true;
}
