// Host test of the panel settings (src/Settings.cpp) in a build without
// MQTT (-D USP_MINI_MQTT=0, the NM-TV, C2 and SDC2 builds with the outage
// schedule).
//
// A panel can be updated from a build with MQTT to one without it. The
// build without MQTT has no room to store the MQTT settings (owner's
// choice of 18.12.2026): it leaves them out. This test checks that:
// - the settings file of a build with MQTT is read, and the other
//   settings in it are taken;
// - the page gets no "mqtt" at all, so it shows no MQTT tab, and the
//   password never reaches it;
// - the next save writes a file without the MQTT settings;
// - a restored backup that has MQTT settings is taken without them.
//
// The build with MQTT reads a file of the same form in
// tests/test_settings.cpp.
//
// Build and run from the project folder (tools/run_host_tests.py does the same):
//   g++ -std=c++17 -I tests/host_settings -I src -I <ArduinoJson folder>
//     tests/test_settings_no_mqtt.cpp -o /tmp/t && /tmp/t
#define USP_MINI_MQTT 0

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

namespace {

int failed = 0;

// Count a failed check and say which one it was.
void expect(const char* what, bool ok) {
  std::printf("%-62s %s\n", what, ok ? "PASS" : "FAIL");
  if (!ok) ++failed;
}

// The settings as JSON text: for the file (`secrets`) or for the page.
std::string text(const Settings& s, bool secrets) {
  JsonDocument doc;
  settingsToJson(s, doc.to<JsonObject>(), secrets);
  std::string out;
  serializeJson(doc, out);
  return out;
}

bool has(const std::string& whole, const char* part) {
  return whole.find(part) != std::string::npos;
}

// The file a build with MQTT left behind.
const char* const kStored = R"({"mode":"mini","brightness":55,"mqtt":{"enabled":true,"discovery":false,
  "host":"192.168.1.10","port":1884,"user":"panel","pass":"broker-secret","topic":"home/panel"}})";

}  // namespace

int main() {
  LittleFS = HostFs();
  ESP = HostEsp();
  LittleFS.files["/usp-mini"] = "USP Mini\n";
  LittleFS.files["/config.json"] = kStored;
  settingsBegin();
  Settings s;
  expect("file of a build with MQTT is loaded", loadSettings(s) && !s.integrityFailed);
  expect("the other settings of the file are taken", s.brightness == 55);

  const std::string page = text(s, false);
  expect("page gets no mqtt settings: no MQTT tab", !has(page, "\"mqtt\""));
  expect("page never gets the broker password", !has(page, "broker-secret"));

  // A save from the page of this build: it sends no "mqtt" key.
  JsonDocument fromPage;
  deserializeJson(fromPage, R"({"brightness":40})");
  settingsApplyJson(s, fromPage.as<JsonObjectConst>());
  expect("a page save is written", saveSettings(s));
  const std::string file = LittleFS.files["/config.json"];
  expect("the saved file has no MQTT settings",
         !has(file, "\"mqtt\"") && !has(file, "broker-secret"));
  expect("the saved file has the new brightness", has(file, "\"brightness\":40"));

  // A backup made by a build with MQTT, restored here.
  JsonDocument backup;
  deserializeJson(backup, kStored);
  settingsApplyJson(s, backup.as<JsonObjectConst>());
  expect("a backup with MQTT settings is taken without them",
         s.brightness == 55 && !has(text(s, true), "\"mqtt\""));

  std::printf("%s\n", failed ? "FAILED" : "all passed");
  return failed ? 1 : 0;
}
