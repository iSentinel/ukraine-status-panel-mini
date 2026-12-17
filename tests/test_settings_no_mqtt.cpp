// Host test of the panel settings (src/Settings.cpp) in a build without
// MQTT (-D USP_MINI_MQTT=0, the NM-TV, C2 and SDC2 builds with the outage
// schedule).
//
// A panel can be updated from a build with MQTT to one without it and
// back. The build without MQTT does not read the MQTT settings (there is
// no room for that code); it keeps their text and writes it back. This
// test checks that:
// - the settings file of the build with MQTT is read, and a save in the
//   build without MQTT writes the same broker settings and password back;
// - the page gets no "mqtt" at all, so it shows no MQTT tab, and the
//   password never reaches it;
// - a save from the page (which sends no "mqtt") changes nothing of it;
// - a backup without secrets (no password in it) does not replace the
//   kept settings, a backup with the password does;
// - an object that is too long is not kept.
//
// The build with MQTT reads a file of the same form in
// tests/test_settings.cpp.
//
// Build and run from the project folder (tools/run_host_tests.py does the same):
//   g++ -std=c++17 -I tests/host_settings -I src -I <ArduinoJson folder>
//     tests/test_settings_no_mqtt.cpp -o /tmp/t && /tmp/t
#define USP_MINI_MQTT 0

#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>

#include "Settings.cpp"

// The settings code asks for the buffer of the kept MQTT text with
// new (std::nothrow). This replacement lets the test take the memory away.
static bool g_noMemory = false;
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
  return g_noMemory ? nullptr : std::malloc(size);
}
void operator delete[](void* block) noexcept { std::free(block); }
void operator delete[](void* block, std::size_t) noexcept { std::free(block); }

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

  // A backup without secrets has no password: the kept settings stay.
  JsonDocument plain;
  deserializeJson(plain, R"({"mqtt":{"enabled":false,"host":"10.0.0.5","port":1883,"user":"x"}})");
  settingsApplyJson(s, plain.as<JsonObjectConst>());
  expect("a backup without the password leaves the kept settings",
         has(text(s, true), "broker-secret") && !has(text(s, true), "10.0.0.5"));

  // A backup with secrets brings its password: it replaces the kept text.
  JsonDocument full;
  deserializeJson(full, R"({"mqtt":{"enabled":true,"host":"10.0.0.7","port":1883,"user":"u",
                            "pass":"other-secret","topic":"t"}})");
  settingsApplyJson(s, full.as<JsonObjectConst>());
  expect("a backup with the password replaces the kept settings",
         has(text(s, true), "other-secret") && has(text(s, true), "10.0.0.7") &&
         !has(text(s, true), "broker-secret"));
  expect("the page still gets nothing of it", !has(text(s, false), "mqtt") &&
         !has(text(s, false), "other-secret"));

  // No memory for the new text: the old one stays, and the failure is
  // told, so a restore is refused as a whole (WebPortal.cpp).
  JsonDocument again;
  deserializeJson(again, R"({"mqtt":{"host":"10.0.0.9","pass":"third-secret"}})");
  g_noMemory = true;
  settingsApplyJson(s, again.as<JsonObjectConst>());
  g_noMemory = false;
  expect("no memory: the kept settings stay and the failure is told",
         s.mqttKeepFailed && has(text(s, true), "other-secret") &&
         !has(text(s, true), "third-secret"));
  settingsApplyJson(s, fromPage.as<JsonObjectConst>());
  expect("a later save without mqtt clears the failure mark", !s.mqttKeepFailed);

  // A text of this form that a build with MQTT would not take (a wrong
  // address) is kept all the same: only that build checks the characters.
  // It then ignores the object and starts with MQTT switched off.
  JsonDocument odd;
  deserializeJson(odd, R"({"mqtt":{"host":"not an address","pass":"odd-secret"}})");
  Settings other = s;
  settingsApplyJson(other, odd.as<JsonObjectConst>());
  expect("values are not checked here, only their kind", has(text(other, true), "not an address"));

  // A copy of the settings that lost the kept text (no memory for it) is
  // found: the save or restore that made the copy is then given up
  // (checkedSettingsTransaction in MiniSettingsIntegrity.h).
  Settings lost = s;
  expect("a full copy has the same kept text", uspmini::sameSettingsStrings(s, lost));
  lost.mqttKept = String();
  expect("a copy without the kept text is found", !uspmini::sameSettingsStrings(s, lost));

  // Too long to be MQTT settings: not kept.
  JsonDocument big;
  big["mqtt"]["pass"] = "p";
  big["mqtt"]["note"] = std::string(500, 'x');
  settingsApplyJson(s, big.as<JsonObjectConst>());
  expect("an object that is too long is not kept",
         has(text(s, true), "other-secret") && text(s, true).size() < 3000 && !s.integrityFailed);

  // The same build reads its own file again and keeps the text.
  expect("the changed settings are written", saveSettings(s));
  Settings later;
  expect("the kept file loads again", loadSettings(later) && has(text(later, true), "other-secret"));

  // A new panel keeps nothing and writes no "mqtt".
  Settings fresh;
  fresh.setDefaults();
  expect("a new panel writes no mqtt settings", !has(text(fresh, true), "mqtt"));

  std::printf("%s: %d failed\n", failed ? "FAIL" : "PASS", failed);
  return failed ? 1 : 0;
}
