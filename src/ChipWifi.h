// ChipWifi.h — the home Wi-Fi that a loader left in the chip.
//
// At the first start after an installation USP Mini has no settings yet. The
// Wi-Fi the panel used before may wait in the chip's own memory. Our loader
// for the SmallTV Ultra puts it there (handOver() in
// src/loader/LoaderOnline.cpp). The installer for the SDC2 joins the network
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
#include <nvs.h>
#include "MiniClearOnce.h"
#endif

namespace chipwifi {

// What read() found. An error is not "none": the network may still be there.
enum class Found : uint8_t { None, Network, Error };

#if defined(ARDUINO_ARCH_ESP8266) || defined(USP_BOARD_SDC2)

// Copy a text field of the chip. It has no end mark when it is full.
template <size_t N>
bool copyField(String& to, const uint8_t (&field)[N]) {
  char text[N + 1] = {};
  memcpy(text, field, N);
  return uspmini::checkedText(to, text, strlen(text));
}

// Copy a network that was read from the chip into `net`.
template <typename Name, typename Password>
Found copyNetwork(WifiCred& net, const Name& name, const Password& password) {
  if (!name[0]) return Found::None;
  return copyField(net.ssid, name) && copyField(net.pass, password) ? Found::Network : Found::Error;
}

#endif

#if defined(ARDUINO_ARCH_ESP8266)

// Read the network into `net`.
inline Found read(WifiCred& net) {
  station_config saved{};
  if (!wifi_station_get_config_default(&saved)) return Found::Error;
  return copyNetwork(net, saved.ssid, saved.password);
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

// The chip is looked at again at every start, so a reset needs nothing more.
inline void checkAgain() {}

#elif defined(USP_BOARD_SDC2)

// Switches the Wi-Fi on for access to the network saved in the chip, and off
// again. This takes a moment, so it is not done at every start.
class SavedStation {
 public:
  SavedStation() {
    WiFi.persistent(true);   // changes must reach the saved copy
    on_ = WiFi.mode(WIFI_STA);
  }
  ~SavedStation() {
    WiFi.mode(WIFI_OFF);
    WiFi.persistent(false);
  }
  bool get(wifi_config_t& saved) { return on_ && esp_wifi_get_config(WIFI_IF_STA, &saved) == ESP_OK; }
  bool set(wifi_config_t& saved) { return on_ && esp_wifi_set_config(WIFI_IF_STA, &saved) == ESP_OK; }

 private:
  bool on_;
};

// The steps of clearOnce(). The mark is kept in the chip's own storage (NVS),
// next to the network itself. The installer removes the mark when it saves a
// network (postWifi() in installer_sdc2/src/installer.cpp).
struct SavedNetwork {
  bool marked() {
    nvs_handle_t store;
    uint8_t mark = 0;
    if (nvs_open("usp", NVS_READONLY, &store) != ESP_OK) return false;
    nvs_get_u8(store, "wifiGone", &mark);
    nvs_close(store);
    return mark == 1;
  }
  void setMark(uint8_t mark = 1) {
    nvs_handle_t store;
    if (nvs_open("usp", NVS_READWRITE, &store) != ESP_OK) return;
    if (nvs_set_u8(store, "wifiGone", mark) == ESP_OK) nvs_commit(store);
    nvs_close(store);
  }
  bool clear() {
    SavedStation station;
    wifi_config_t saved{}, none{};
    if (!station.get(saved)) return false;
    return !saved.sta.ssid[0] || station.set(none);
  }
};

// Read the network into `net`.
inline Found read(WifiCred& net) {
  SavedStation station;
  wifi_config_t saved{};
  if (!station.get(saved)) return Found::Error;
  if (saved.sta.ssid[0]) SavedNetwork().setMark(0);   // one from an earlier time would be wrong now
  return copyNetwork(net, saved.sta.ssid, saved.sta.password);
}

// Remove the network from the chip, for the same reason as above.
inline void forget() {
  SavedNetwork network;
  uspmini::clearOnce(network);
}

// After a reset to factory settings: the next start looks at the chip again.
inline void checkAgain() { SavedNetwork().setMark(0); }

#else

inline Found read(WifiCred&) { return Found::None; }
inline void forget() {}
inline void checkAgain() {}

#endif

}  // namespace chipwifi
