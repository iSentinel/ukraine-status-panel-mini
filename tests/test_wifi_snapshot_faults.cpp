#include "../src/MiniWifiSettingsApply.h"
#include <cassert>
#include <string>

struct FaultText {
  static unsigned writes;
  static unsigned failAt;
  std::string value;
  size_t length() const { return value.size(); }
  const char* c_str() const { return value.c_str(); }
  FaultText& operator=(const char* p) {
    if (++writes != failAt) value = p;
    return *this;
  }
};
unsigned FaultText::writes = 0;
unsigned FaultText::failAt = 0;
struct WifiSettings {
  struct Cred { FaultText ssid, pass; };
  Cred wifi[4];
  unsigned wifiCount = 1;
};
static WifiSettings seed() {
  WifiSettings s;
  s.wifi[0].ssid.value = "Home";
  s.wifi[0].pass.value = "old-password";
  FaultText::writes = 0;
  FaultText::failAt = 0;
  return s;
}
int main() {
  JsonDocument explicitDoc, retainDoc;
  assert(!deserializeJson(explicitDoc, R"([{"ssid":"Home","pass":"new-password"}])"));
  assert(!deserializeJson(retainDoc, R"([{"ssid":"Home"}])"));
  auto s = seed();
  assert(uspmini::applyWifiList(s, explicitDoc.as<JsonArrayConst>()));
  assert(FaultText::writes == 2);
  assert(s.wifi[0].pass.value == "new-password");
  s = seed();
  FaultText::failAt = 1;
  assert(!uspmini::applyWifiList(s, retainDoc.as<JsonArrayConst>()));
  assert(s.wifiCount == 1 && s.wifi[0].ssid.value == "Home");
  assert(s.wifi[0].pass.value == "old-password");
  s = seed();
  FaultText::failAt = 2;
  assert(!uspmini::applyWifiList(s, retainDoc.as<JsonArrayConst>()));
  assert(s.wifiCount == 1 && s.wifi[0].pass.value == "old-password");
  s = seed();
  assert(uspmini::applyWifiList(s, retainDoc.as<JsonArrayConst>()));
  assert(s.wifi[0].pass.value == "old-password");
}
