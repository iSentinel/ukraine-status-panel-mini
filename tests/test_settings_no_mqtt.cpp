// Host test of the panel settings (src/Settings.cpp) in a build without
// MQTT (-D USP_MINI_MQTT=0, the NM-TV, C2 and SDC2 builds with the outage
// schedule).
//
// A panel can be updated from a build with MQTT to one without it and
// back. This test checks that the MQTT settings then survive:
// - the settings file of the build with MQTT is read, and a save in the
//   build without MQTT writes the same broker settings and password back;
// - the page gets no "mqtt" at all, so it shows no MQTT tab, and the
//   password never reaches it;
// - a save from the page (which sends no "mqtt") changes nothing of it;
// - a wrong "mqtt" object changes nothing (the web page check refuses it
//   with the same MqttSettings::valid before it gets here).
//
// The file this build writes is the text kMqttKeptFile checks; the build
// with MQTT reads a file of that form in tests/test_settings.cpp.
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
const char* const kStored = R"({"mode":"mini","mqtt":{"enabled":true,"discovery":false,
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

  const std::string page = text(s, false);
  expect("page gets no mqtt settings: no MQTT tab", !has(page, "\"mqtt\""));
  expect("page never gets the broker password", !has(page, "broker-secret"));

  // A save from the page of this build: it sends no "mqtt" key.
  JsonDocument fromPage;
  deserializeJson(fromPage, R"({"brightness":40})");
  settingsApplyJson(s, fromPage.as<JsonObjectConst>());
  expect("a page save is written", saveSettings(s));

  const std::string file = LittleFS.files["/config.json"];
  expect("file keeps the broker address, port, user and topic",
         has(file, "\"host\":\"192.168.1.10\"") && has(file, "\"port\":1884") &&
         has(file, "\"user\":\"panel\"") && has(file, "\"topic\":\"home/panel\""));
  expect("file keeps the switches", has(file, "\"enabled\":true") && has(file, "\"discovery\":false"));
  expect("file keeps the broker password", has(file, "\"pass\":\"broker-secret\""));

  // A wrong object (a port that is no port) is not taken, in any part.
  JsonDocument wrong;
  deserializeJson(wrong, R"({"mqtt":{"host":"10.0.0.5","port":70000,"user":"other"}})");
  expect("a wrong mqtt object is seen as wrong",
         !MqttSettings::valid(wrong["mqtt"].as<JsonObjectConst>()));
  settingsApplyJson(s, wrong.as<JsonObjectConst>());
  expect("a wrong mqtt object changes nothing",
         std::string(s.mqtt.host) == "192.168.1.10" && s.mqtt.port == 1884 &&
         std::string(s.mqtt.user) == "panel" && !s.integrityFailed);

  // The same build reads its own file again.
  Settings later;
  expect("the kept file loads again", loadSettings(later) &&
         std::string(later.mqtt.pass) == "broker-secret" && later.mqtt.port == 1884 && later.mqtt.enabled);

  std::printf("%s: %d failed\n", failed ? "FAIL" : "PASS", failed);
  return failed ? 1 : 0;
}
