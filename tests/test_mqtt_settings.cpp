// Tries the saved MQTT settings and their JSON form
// (src/MiniMqttSettings.h) on a computer.
//
// Needs the one-file ArduinoJson.h 7.4.3 in a folder, here /tmp/aj743:
//   g++ -std=c++17 -Wall -Wextra -I src -I /tmp/aj743 tests/test_mqtt_settings.cpp -o /tmp/test_mqtt_settings
//   /tmp/test_mqtt_settings
//
// Checks the defaults, that the password leaves the panel only in the full
// copy, that an export without secrets restored on the same panel keeps
// the stored password, that a wrong object changes nothing, and that only
// a real change opens the broker connection again. Also the topic of the
// "Home server" screen ("widgetTopic", issue 108): empty by default, also
// for a settings file saved before it existed, one exact topic without
// wildcards, and a change of it opens the connection again. With
// -D USP_MINI_MQTT_WIDGETS=0 (tests/test_mqtt_settings_no_widgets.cpp)
// the setting is not kept at all. The same for "commands" (phase 4): off
// by default, true or false only. Every check prints PASS
// or FAIL; the program ends with 1 when any check failed.
#include <cstdio>
#include <cstring>
#include <string>
#include "MiniMqttSettings.h"

namespace {
int check(const char* name, bool ok) {
  std::printf("%-58s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

// Reads `json` into the settings; true when it was taken.
bool apply(MqttSettings& m, const char* json) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) return false;
  return m.fromJson(doc.as<JsonObjectConst>());
}

// The settings as JSON text.
std::string dump(const MqttSettings& m, bool includeSecrets) {
  JsonDocument doc;
  m.toJson(doc.to<JsonObject>(), includeSecrets);
  std::string out;
  serializeJson(doc, out);
  return out;
}

// Settings with a broker and a stored password.
MqttSettings saved() {
  MqttSettings m;
  m.setDefaults();
  apply(m, R"({"enabled":true,"host":"192.168.1.10","port":1884,"user":"panel",
               "pass":"s3cret","topic":"home/panel","discovery":false})");
  return m;
}

int testDefaults() {
  int failed = 0;
  MqttSettings m;
  m.setDefaults();
  failed += check("default: off, port 1883, discovery on, no texts",
                  !m.enabled && m.port == 1883 && m.discovery && !m.host[0] && !m.user[0] &&
                  !m.pass[0] && !m.topic[0]);
  failed += check("an empty object keeps everything", apply(m, "{}") && !m.enabled && m.revision == 0);
  return failed;
}

int testSecrets() {
  int failed = 0;
  const MqttSettings m = saved();
  failed += check("all fields are taken", m.enabled && !strcmp(m.host, "192.168.1.10") &&
                  m.port == 1884 && !strcmp(m.user, "panel") && !strcmp(m.pass, "s3cret") &&
                  !strcmp(m.topic, "home/panel") && !m.discovery);
  const std::string web = dump(m, false);
  failed += check("web API and usual export: no password", web.find("s3cret") == std::string::npos &&
                  web.find("\"pass\"") == std::string::npos);
  failed += check("web API says a password is stored", web.find("\"passSet\":true") != std::string::npos);
  failed += check("full copy holds the password", dump(m, true).find("\"pass\":\"s3cret\"") != std::string::npos);
  MqttSettings same = m;
  failed += check("export without secrets restored here keeps the password",
                  apply(same, web.c_str()) && !strcmp(same.pass, "s3cret") && same.revision == m.revision);
  MqttSettings other;
  other.setDefaults();
  failed += check("the same export on another panel: no password there",
                  apply(other, web.c_str()) && !other.pass[0] && !strcmp(other.host, "192.168.1.10"));
  MqttSettings full;
  full.setDefaults();
  failed += check("full copy restores the password",
                  apply(full, dump(m, true).c_str()) && !strcmp(full.pass, "s3cret"));
  MqttSettings m2 = m;
  failed += check("empty password keeps the stored one", apply(m2, R"({"pass":""})") && !strcmp(m2.pass, "s3cret"));
  failed += check("removePass deletes it", apply(m2, R"({"removePass":true})") && !m2.pass[0]);
  failed += check("a new password wins over removePass",
                  apply(m2, R"({"pass":"new","removePass":true})") && !strcmp(m2.pass, "new"));
  return failed;
}

int testRefused() {
  int failed = 0;
  const char* bad[] = {
      R"({"host":"broker.local"})",          // a name: no name lookup
      R"({"host":"192.168.1.999"})",
      R"({"host":5})",
      R"({"port":0})",
      R"({"port":70000})",
      R"({"port":"1883"})",
      R"({"topic":"home/#"})",
      R"({"topic":"/home"})",
      R"({"enabled":"yes"})",
      R"({"discovery":1})",
      R"({"user":"a\nb"})",
      R"({"user":"123456789012345678901234567890123"})",   // 33 bytes
      R"({"pass":"a\u0000b"})",              // a zero byte inside
      R"({"enabled":false,"host":"10.0.0.1","port":0})",   // one wrong value
  };
  bool allRefused = true, untouched = true;
  for (const char* json : bad) {
    MqttSettings m = saved();
    const MqttSettings before = m;
    const bool taken = apply(m, json);
    if (taken) std::printf("  taken by mistake: %s\n", json);
    allRefused = allRefused && !taken;
    untouched = untouched && m.same(before) && m.revision == before.revision;
  }
  failed += check("wrong objects are refused", allRefused);
  failed += check("a refused object changes nothing", untouched);
  MqttSettings m = saved();
  JsonDocument doc;
  failed += check("no object at all is refused", !m.fromJson(doc.as<JsonObjectConst>()));
  failed += check("longest texts fit", apply(m,
      R"({"host":"255.255.255.255","user":"12345678901234567890123456789012",
          "pass":"1234567890123456789012345678901234567890123456789012345678901234",
          "topic":"123456789012345678901234567890123456789012345678"})") &&
      strlen(m.user) == 32 && strlen(m.pass) == 64 && strlen(m.topic) == 48);
  return failed;
}

int testRevision() {
  int failed = 0;
  MqttSettings m = saved();
  const uint16_t start = m.revision;
  apply(m, dump(m, false).c_str());
  failed += check("saving the same settings again: no reconnect", m.revision == start);
  apply(m, R"({"port":1885})");
  failed += check("a changed port: reconnect", m.revision == uint16_t(start + 1));
  apply(m, R"({"pass":"other"})");
  failed += check("a changed password: reconnect", m.revision == uint16_t(start + 2));
  apply(m, R"({"enabled":false})");
  failed += check("switching off: noticed", m.revision == uint16_t(start + 3) && !m.enabled);
  return failed;
}
}  // namespace

#if USP_MINI_MQTT_WIDGETS
int testWidgetTopic() {
  int failed = 0;
  MqttSettings m = saved();
  failed += check("Home server topic: empty in an older settings file", !m.widgetTopic[0]);
  const uint16_t start = m.revision;
  failed += check("Home server topic taken", apply(m, R"({"widgetTopic":"home/panel/screen"})") &&
                  !strcmp(m.widgetTopic, "home/panel/screen") && m.revision == uint16_t(start + 1));
  failed += check("Home server topic in the export (not a secret)",
                  dump(m, false).find("\"widgetTopic\":\"home/panel/screen\"") != std::string::npos);
  MqttSettings restored;
  restored.setDefaults();
  failed += check("Home server topic restored from the export",
                  apply(restored, dump(m, false).c_str()) && !strcmp(restored.widgetTopic, "home/panel/screen"));
  for (const char* bad : {R"({"widgetTopic":"home/+/screen"})", R"({"widgetTopic":"home/#"})",
                          R"({"widgetTopic":"home/"})", R"({"widgetTopic":7})",
                          R"({"widgetTopic":"1234567890123456789012345678901234567890123456789"})"}) {
    const MqttSettings before = m;
    failed += check(bad, !apply(m, bad) && m.same(before));
  }
  failed += check("Home server topic cleared", apply(m, R"({"widgetTopic":""})") && !m.widgetTopic[0] &&
                  m.revision == uint16_t(start + 2));
  return failed;
}
#else
int testWidgetTopic() {
  MqttSettings m = saved();
  const bool taken = apply(m, R"({"widgetTopic":"home/panel/screen"})");
  return check("no Home server topic in this build: not kept, not written",
               taken && dump(m, true).find("widgetTopic") == std::string::npos);
}
#endif

#if USP_MINI_MQTT_WIDGETS
int testCommands() {
  int failed = 0;
  MqttSettings m = saved();
  failed += check("commands: off in an older settings file", !m.commands);
  const uint16_t start = m.revision;
  failed += check("commands switched on: reconnect", apply(m, R"({"commands":true})") &&
                  m.commands && m.revision == uint16_t(start + 1));
  failed += check("commands in the export",
                  dump(m, false).find("\"commands\":true") != std::string::npos);
  failed += check("commands kept when the key is not sent", apply(m, R"({"port":1883})") && m.commands);
  const MqttSettings before = m;
  failed += check("commands: not true or false, refused",
                  !apply(m, R"({"commands":1})") && m.same(before));
  return failed;
}
#else
int testCommands() {
  MqttSettings m = saved();
  const bool taken = apply(m, R"({"commands":true})");
  const MqttSettings before = m;
  return check("no commands in this build: not kept, not written",
               taken && dump(m, true).find("commands") == std::string::npos) +
         check("no commands in this build: a wrong value is still refused",
               !apply(m, R"({"commands":"yes"})") && m.same(before));
}
#endif

int main() {
  int failed = testDefaults() + testSecrets() + testRefused() + testRevision() + testWidgetTopic() +
               testCommands();
  std::printf("%s: %d failed\n", failed ? "FAIL" : "PASS", failed);
  return failed ? 1 : 0;
}
