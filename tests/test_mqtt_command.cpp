// Commands from Home Assistant over MQTT (issue 108, phase 4): the fixed
// list, refusals and the screen names of the "Show screen" control
// (src/MiniMqttCommand.h).
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_mqtt_command.cpp
#include <ArduinoJson.h>
#include <cstdio>
#include <string>
#include "MiniMqttCommand.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// Read `text` as the panel does; 0 = a command it carries out.
static uint8_t read(const std::string& text, MqttCommand& out) {
  JsonDocument doc;
  if (readWidgetJson(doc, text.c_str(), text.size()) != WidgetError::None) return 1;
  return readMqttCommand(doc.as<JsonObjectConst>(), out);
}
static uint8_t read(const std::string& text) {
  MqttCommand out;
  return read(text, out);
}
static uint8_t refused(MqttCommandError error) { return uint8_t(error); }

static void testGood() {
  MqttCommand c;
  check("brightness 40", read("{\"brightness\":40}", c) == 0 &&
        c.kind == MqttCommandKind::Brightness && c.brightness == 40);
  check("brightness 0 and 100 are the limits",
        read("{\"brightness\":0}") == 0 && read("{\"brightness\":100}") == 0);
  check("screen weather", read("{\"screen\":\"weather\"}", c) == 0 &&
        c.kind == MqttCommandKind::Screen && c.page == Page::Weather);
  check("screen widgets", read("{\"screen\":\"widgets\"}", c) == 0 && c.page == Page::Widgets);
  check("a message with sec and id",
        read("{\"notice\":\"Прання завершено\",\"sec\":15,\"id\":\"washer\"}", c) == 0 &&
        c.kind == MqttCommandKind::Notice && c.notice.sec == 15 &&
        !strcmp(c.notice.text, "Прання завершено") && !strcmp(c.notice.id, "washer"));
  check("a message as Home Assistant sends it (tojson)",
        read("{\"notice\":\"Door \\\"A\\\" open\"}", c) == 0 &&
        !strcmp(c.notice.text, "Door \"A\" open"));
  check("a message with a priority and a ttl",
        read("{\"notice\":\"Leak\",\"priority\":\"high\",\"ttl\":900}", c) == 0 &&
        c.notice.priority == NoticePriority::High && c.notice.ttl == 900);
}

static void testRefused() {
  struct { const char* what; std::string text; uint8_t error; } cases[] = {
      {"empty object", "{}", refused(MqttCommandError::Unknown)},
      {"reboot is not on the list", "{\"reboot\":true}", refused(MqttCommandError::Unknown)},
      {"update is not on the list", "{\"ota\":\"http://x/fw.bin\"}", refused(MqttCommandError::Unknown)},
      {"settings are not on the list", "{\"brightness\":40,\"wifi\":\"x\"}",
       refused(MqttCommandError::Unknown)},
      {"two commands at once", "{\"brightness\":40,\"screen\":\"time\"}",
       refused(MqttCommandError::Unknown)},
      {"sec without a message", "{\"brightness\":40,\"sec\":5}", refused(MqttCommandError::Unknown)},
      {"id without a message", "{\"screen\":\"time\",\"id\":\"x\"}", refused(MqttCommandError::Unknown)},
      {"priority without a message", "{\"brightness\":40,\"priority\":\"high\"}",
       refused(MqttCommandError::Unknown)},
      {"ttl without a message", "{\"screen\":\"time\",\"ttl\":60}",
       refused(MqttCommandError::Unknown)},
      {"brightness 101", "{\"brightness\":101}", refused(MqttCommandError::Brightness)},
      {"brightness -1", "{\"brightness\":-1}", refused(MqttCommandError::Brightness)},
      {"brightness 40.5", "{\"brightness\":40.5}", refused(MqttCommandError::Brightness)},
      {"brightness as text", "{\"brightness\":\"40\"}", refused(MqttCommandError::Brightness)},
      {"brightness null", "{\"brightness\":null}", refused(MqttCommandError::Brightness)},
      {"unknown screen", "{\"screen\":\"alert\"}", refused(MqttCommandError::Screen)},
      {"screen a number", "{\"screen\":3}", refused(MqttCommandError::Screen)},
      {"screen with a capital", "{\"screen\":\"Weather\"}", refused(MqttCommandError::Screen)},
      {"empty message", "{\"notice\":\"\"}", uint8_t(NoticeError::Text)},
      {"message sec 61", "{\"notice\":\"a\",\"sec\":61}", uint8_t(NoticeError::Sec)},
      {"message of an unknown priority", "{\"notice\":\"a\",\"priority\":\"top\"}",
       uint8_t(NoticeError::Priority)},
  };
  for (const auto& c : cases) {
    const std::string what = std::string("refused: ") + c.what;
    check(what.c_str(), read(c.text) == c.error);
  }
}

static void testScreenOptions() {
  char out[256];
  check("screen names fit", mqttScreenOptions(out, sizeof(out)));
  check("they start with the clock", !strncmp(out, "\"time\",\"weather\"", 16));
  check("the alert screen is not one to ask for", !strstr(out, "alert"));
  // Every name in the list is taken back by the "screen" command.
  bool all = true;
  Page page;
  for (uint8_t i = 0; namedPage(i, page); ++i) {
    MqttCommand c;
    const std::string text = std::string("{\"screen\":\"") + pageName(page) + "\"}";
    all = all && read(text, c) == 0 && c.page == page;
  }
  check("every listed name is a screen command", all);
  check("too small a buffer", !mqttScreenOptions(out, 20));
}

static void testDirectDiscovery() {
  char options[256], expected[kMqttPayloadMax], actual[kMqttPayloadMax];
  const MqttDevice d{"usp_test", "panel", "esp8266", "0.6.1", "http://192.168.1.1/"};
  check("options fit", mqttScreenOptions(options, sizeof(options)));
  bool equal = true;
  for (size_t index = kMqttSensorCount; index < kMqttDiscoveryCount; ++index) {
    for (size_t cap = 0; cap <= sizeof(actual); ++cap) {
      const size_t a = mqttControlJson(index, d, "usp-mini/test", options, expected, cap);
      const size_t b = mqttControlJsonWith(index, d, "usp-mini/test",
          [](size_t control, char* dst, size_t size, size_t& used) {
            if (control == 1) return mqttScreenControlFields(dst, size, used);
            return mqttAdded(mqttControlFields(control, "", dst + used, size - used), size, used);
          }, actual, cap);
      equal = equal && a == b && (!a || !strcmp(expected, actual));
    }
  }
  check("direct discovery matches at every capacity", equal);
}

int main() {
  testGood();
  testRefused();
  testScreenOptions();
  testDirectDiscovery();
  std::printf(failed ? "%d checks FAILED\n" : "all checks passed\n", failed);
  return failed ? 1 : 0;
}
