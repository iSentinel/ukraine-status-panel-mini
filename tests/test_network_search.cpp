// Host test of the list of Wi-Fi networks for the settings page (#476):
// a failed search is not an empty list.
#include <cassert>
#include <cstdio>
#include <string>
#include "NetworkSearch.h"

struct Radio {
  int result = 0;
  int deleted = 0;
  int scanNetworks() { return result; }
  std::string SSID(int i) { return "Net " + std::to_string(i); }
  int RSSI(int i) { return -40 - i; }
  void scanDelete() { ++deleted; }
};

static std::string search(int result, bool expected) {
  Radio radio;
  radio.result = result;
  JsonDocument doc;
  assert(uspmini::findNetworks(radio, doc, [](int i) { return i == 1; }) == expected);
  assert(radio.deleted == 1);   // the memory of the search is always given back
  std::string text;
  serializeJson(doc, text);
  return text;
}

int main() {
  search(-2, false);   // the search failed
  search(-1, false);   // one is still running
  assert(search(0, true) == "[]");
  assert(search(2, true) == "[{\"ssid\":\"Net 0\",\"rssi\":-40,\"enc\":true},"
                            "{\"ssid\":\"Net 1\",\"rssi\":-41,\"enc\":false}]");
  JsonDocument many;
  assert(!deserializeJson(many, search(32, true)));
  assert(many.as<JsonArray>().size() == 25);
  std::puts("test_network_search: OK");
}
