// ChipWifi.h — the home Wi-Fi that a loader left in the chip.
//
// At the first start after an installation USP Mini has no settings yet. The
// Wi-Fi the panel used before may wait in the chip's own memory. Our loader
// for the SmallTV Ultra puts it there (onlineHandOver() in
// src/loader/LoaderOnline.h). The installer for the SDC2 joins the network
// that it finds there, or saves the one typed on its page (installer_sdc2).
// Taken from there, it need not be typed again. The other boards have no such
// installer yet (issue 430) and start with the setup network as before.
#pragma once
#include "MiniSettingsIntegrity.h"
#include "Platform.h"
#include "Settings.h"
#if defined(ARDUINO_ARCH_ESP8266)
extern "C" {
#include <user_interface.h>
}
#elif defined(USP_BOARD_SDC2)
#include <esp_wifi.h>
#endif

namespace chipwifi {

#if defined(ARDUINO_ARCH_ESP8266) || defined(USP_BOARD_SDC2)

// Copy a text field of the chip. It has no end mark when it is full.
template <size_t N>
bool copyField(String& to, const uint8_t (&field)[N]) {
  char text[N + 1] = {};
  memcpy(text, field, N);
  return uspmini::checkedText(to, text, strlen(text));
}

#endif

#if defined(ARDUINO_ARCH_ESP8266)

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

#elif defined(USP_BOARD_SDC2)

// True while the Wi-Fi is on because read() found a network.
inline bool g_found = false;

// Read the network into `net`. False when the chip has none. The Wi-Fi must be
// on for this, which takes time and memory: call it only at the first start.
inline bool read(WifiCred& net) {
  WiFi.persistent(true);   // so that forget() reaches the saved copy
  wifi_config_t saved{};
  g_found = WiFi.mode(WIFI_STA) &&
            esp_wifi_get_config(WIFI_IF_STA, &saved) == ESP_OK && saved.sta.ssid[0] &&
            copyField(net.ssid, saved.sta.ssid) && copyField(net.pass, saved.sta.password);
  if (!g_found) WiFi.mode(WIFI_OFF);
  WiFi.persistent(false);
  return g_found;
}

// Remove the network that read() found, for the same reason as above.
inline void forget() {
  if (!g_found) return;
  g_found = false;
  wifi_config_t none{};
  esp_wifi_set_config(WIFI_IF_STA, &none);
  WiFi.mode(WIFI_OFF);
}

#else

inline bool read(WifiCred&) { return false; }
inline void forget() {}

#endif

}  // namespace chipwifi
