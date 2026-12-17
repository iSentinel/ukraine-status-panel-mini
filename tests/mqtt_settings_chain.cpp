// One step of the MQTT settings chain test (tests/test_mqtt_settings_chain.py).
//
// The test builds this file twice from the real settings code
// (src/Settings.cpp): once as a build with MQTT (-DUSP_MINI_MQTT=1) and
// once as a build without it (-DUSP_MINI_MQTT=0). The two programs pass
// one settings file to each other, like a panel that is updated from one
// build to the other and back.
//
// Run: <program> <step> <settings file>
//   store   (with MQTT)     writes the longest allowed MQTT settings
//   save    (both)          loads the file, changes the brightness, saves
//   refuse  (without MQTT)  offers objects that must not be kept, saves
//   check   (with MQTT)     loads the file and compares every MQTT value
// The program ends with 1 when the step failed.
#include <cstdio>
#include <fstream>
#include <sstream>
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

// The longest values a build with MQTT takes. Quotes and backslashes are
// written as two characters each in the file, so they make it longest.
const std::string kHost = "255.255.255.255";
const std::string kUser(uspmini::kMqttUserSize - 1, '"');
const std::string kPass(uspmini::kMqttPassSize - 1, '\\');
const std::string kTopic(uspmini::kMqttTopicSize - 1, 't');

// Starts the made-up panel with the settings file `path`, if it exists.
void boot(const char* path) {
  LittleFS = HostFs();
  ESP = HostEsp();
  LittleFS.files["/usp-mini"] = "USP Mini\n";
  std::ifstream in(path);
  if (in) {
    std::stringstream text;
    text << in.rdbuf();
    LittleFS.files["/config.json"] = text.str();
  }
  settingsBegin();
}

// Saves the settings and copies the panel's file to `path`.
bool keep(const Settings& s, const char* path) {
  if (!saveSettings(s)) return false;
  std::ofstream(path) << std::string(LittleFS.files["/config.json"]);
  return true;
}

// Takes the JSON text `json` into the settings, as a save or a restore does.
void take(Settings& s, const std::string& json) {
  JsonDocument doc;
  deserializeJson(doc, json);
  settingsApplyJson(s, doc.as<JsonObjectConst>());
}

#if USP_MINI_MQTT
bool store(const char* path) {
  Settings s;
  s.setDefaults();
  JsonDocument doc;
  JsonObject m = doc["mqtt"].to<JsonObject>();
  m["enabled"] = true;
  m["discovery"] = false;
  m["host"] = kHost;
  m["port"] = 65535;
  m["user"] = kUser;
  m["pass"] = kPass;
  m["topic"] = kTopic;
  settingsApplyJson(s, doc.as<JsonObjectConst>());
  return std::string(s.mqtt.pass) == kPass && keep(s, path);
}

bool check(const char* path) {
  Settings s;
  if (!loadSettings(s) || s.integrityFailed) return false;
  return s.mqtt.enabled && !s.mqtt.discovery && s.mqtt.port == 65535 &&
         std::string(s.mqtt.host) == kHost && std::string(s.mqtt.user) == kUser &&
         std::string(s.mqtt.pass) == kPass && std::string(s.mqtt.topic) == kTopic &&
         keep(s, path);
}
#else
bool refuse(const char* path) {
  Settings s;
  if (!loadSettings(s)) return false;
  const String before = s.mqttKept;
  take(s, R"({"mqtt":"text, not an object"})");
  take(s, R"({"mqtt":{"pass":7}})");
  take(s, R"({"mqtt":{"pass":"x","removePass":true}})");
  take(s, R"({"mqtt":{"pass":"x","port":70000}})");
  take(s, R"({"mqtt":{"pass":"x","port":0}})");
  take(s, R"({"mqtt":{"pass":"x","port":-1}})");
  take(s, R"({"mqtt":{"pass":"x","port":1883.5}})");
  take(s, R"({"mqtt":{"pass":"x","port":"1883"}})");
  take(s, R"({"mqtt":{"pass":"x","port":true}})");
  take(s, R"({"mqtt":{"pass":"x","port":4294968179}})");
  take(s, R"({"mqtt":{"pass":"x","enabled":"yes"}})");
  take(s, R"({"mqtt":{"pass":"x","note":")" + std::string(kMqttKeptMax, 'n') + "\"}}");
  take(s, R"({"mqtt":{"enabled":false,"host":"10.0.0.5"}})");   // backup without secrets
  return before.length() > 0 && s.mqttKept == before && keep(s, path);
}
#endif

bool save(const char* path) {
  Settings s;
  if (!loadSettings(s)) return false;
  take(s, R"({"brightness":40})");
  return keep(s, path);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  const std::string step = argv[1];
  boot(argv[2]);
  bool ok = false;
  if (step == "save") ok = save(argv[2]);
#if USP_MINI_MQTT
  if (step == "store") ok = store(argv[2]);
  if (step == "check") ok = check(argv[2]);
#else
  if (step == "refuse") ok = refuse(argv[2]);
#endif
  std::printf("%s: %s\n", step.c_str(), ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}
