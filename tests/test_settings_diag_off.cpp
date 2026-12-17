// Host test of the settings code (src/Settings.cpp) in a build without
// the diagnostics screen (USP_MINI_DIAG_SCREEN=0, F05): the owner's choice
// of that screen (bit 8192 of "miniScreens") is kept in the settings file,
// so an update to a build with the screen shows it again. The screen is
// left out only while the panel runs (test_diag_screen_off.cpp).
//
// Build and run from the project folder (tools/run_host_tests.py does the same):
//   g++ -std=c++17 -I tests/host_settings -I src -I <ArduinoJson folder>
//     tests/test_settings_diag_off.cpp -o /tmp/t && /tmp/t
#define USP_MINI_DIAG_SCREEN 0
#include <cstdio>
#include <string>

#include "Settings.cpp"

// The objects the Arduino core gives to the firmware.
HostSerial Serial;
HostEsp ESP;
HostWiFi WiFi;
HostUpdate Update;
HostMdns MDNS;
HostFs LittleFS;

int main() {
  Settings s;
  s.setDefaults();
  JsonDocument in;
  deserializeJson(in, R"({"clock":{"miniScreens":8195}})");   // clock, weather, diagnostics
  settingsApplyJson(s, in.as<JsonObjectConst>());
  if (s.integrityFailed || s.clock.miniScreens != 8195) {
    std::printf("FAIL: the diagnostics screen bit is not kept (%u)\n", unsigned(s.clock.miniScreens));
    return 1;
  }
  // Written to the file and read back: still there.
  JsonDocument file;
  settingsToJson(s, file.to<JsonObject>(), true);
  Settings back;
  back.setDefaults();
  settingsApplyJson(back, file.as<JsonObjectConst>());
  if (back.clock.miniScreens != 8195) {
    std::printf("FAIL: the bit is lost in the settings file (%u)\n", unsigned(back.clock.miniScreens));
    return 1;
  }
  std::puts("PASS: build without the diagnostics screen keeps its bit in the settings");
  return 0;
}
