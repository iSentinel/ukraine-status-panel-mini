#pragma once
// The list of Wi-Fi networks for the settings page (GET /api/scan).
//
// The radio is a template parameter, so tests/test_network_search.cpp runs
// this code on a computer.
#include <ArduinoJson.h>
#include <stdint.h>
#include "MiniFlashText.h"

namespace uspmini {

// The page shows at most this many networks.
constexpr int kMaxFoundNetworks = 25;
// ESP32: longest wait for one search. The core's own limit is 60 s, and the
// panel does nothing else meanwhile. Shorter than the page's wait (SCAN_MS
// in webui.html), so the page still gets the answer.
constexpr uint32_t kNetworkSearchMs = 15000;

/**
 * Search for networks and write them into `doc` as a list. The panel waits
 * for the end of the search, so there is never a second one.
 *
 * @param wifi    the Wi-Fi library.
 * @param doc     gets the list; empty when there are no networks.
 * @param isOpen  tells whether network number i has no password.
 * @return false when the search failed: then nothing is known, and an empty
 *         list would be wrong.
 */
template <class Radio, class IsOpen>
bool findNetworks(Radio& wifi, JsonDocument& doc, IsOpen isOpen) {
  const int found = wifi.scanNetworks();   // below 0: failed or refused
  const int count = found < kMaxFoundNetworks ? found : kMaxFoundNetworks;
  JsonArray list = doc.to<JsonArray>();
  for (int i = 0; i < count && !doc.overflowed(); i++) {
    JsonObject network = list.add<JsonObject>();
    network[USP_KEY("ssid")] = wifi.SSID(i);
    network[USP_KEY("rssi")] = wifi.RSSI(i);
    network[USP_KEY("enc")] = !isOpen(i);
  }
  wifi.scanDelete();   // also ends a search that took too long
  return found >= 0;
}

}  // namespace uspmini
