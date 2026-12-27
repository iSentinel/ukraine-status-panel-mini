// ChipWifi.h — the home Wi-Fi that a loader left in the chip.
//
// At the first start after an installation USP Mini has no settings yet. The
// Wi-Fi the panel used before may wait in the chip's own memory: our loader
// for the SmallTV Ultra puts it there (onlineHandOver() in
// src/loader/LoaderOnline.h). Taken from there, it need not be typed again.
// Only the ESP8266 for now: what the ESP32 boards keep is not known yet
// (issue 430), so they start with the setup network as before.
#pragma once
#include "MiniSettingsIntegrity.h"
#include "Platform.h"
#include "Settings.h"
#if defined(ARDUINO_ARCH_ESP8266)
extern "C" {
#include <user_interface.h>
}

namespace chipwifi {

// Copy a text field of the chip. It has no end mark when it is full.
template <size_t N>
bool copyField(String& to, const uint8_t (&field)[N]) {
  char text[N + 1] = {};
  memcpy(text, field, N);
  return uspmini::checkedText(to, text, strlen(text));
}

// Read the network into `net`. False when the chip has none.
inline bool read(WifiCred& net) {
  station_config saved{};
  return wifi_station_get_config_default(&saved) && saved.ssid[0] &&
         copyField(net.ssid, saved.ssid) && copyField(net.pass, saved.password);
}

// Remove the network from the chip, if there is one: USP Mini does not use it
// after the first start, and a reset to factory settings must not leave a
// password on the panel.
inline void forget() {
  station_config saved{};
  if (!wifi_station_get_config_default(&saved) || !saved.ssid[0]) return;
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);   // the chip saves a network only in this mode
  station_config none{};
  wifi_station_set_config(&none);
  WiFi.mode(WIFI_OFF);
}

}  // namespace chipwifi

#else

namespace chipwifi {
inline bool read(WifiCred&) { return false; }
inline void forget() {}
}  // namespace chipwifi

#endif
