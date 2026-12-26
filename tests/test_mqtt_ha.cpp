// Tries the MQTT / Home Assistant names and messages (src/MiniMqttHa.h) on
// a computer.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_mqtt_ha.cpp -o /tmp/test_mqtt_ha
//   /tmp/test_mqtt_ha
//
// Checks which broker addresses, topics and passwords are taken, the panel
// id and the automatic topic, the discovery and state messages (they must
// fit the message size and stay valid JSON in shape), and the wait between
// connection attempts. Every check prints PASS or FAIL; the program ends
// with 1 when any check failed.
#include <cstdio>
#include <cstring>
#include <string>
#include "MiniMqttHa.h"

using namespace uspmini;

namespace {
int check(const char* name, bool ok) {
  std::printf("%-52s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

const uint8_t kMac[6] = {0x02, 0x00, 0x00, 0x4d, 0x5e, 0x6f};

int testHosts() {
  int failed = 0;
  failed += check("host: IPv4 address", mqttValidHost("192.168.1.10"));
  failed += check("host: a name is refused (no name lookup)", !mqttValidHost("homeassistant.local"));
  failed += check("host: empty refused", !mqttValidHost(""));
  failed += check("host: scheme refused", !mqttValidHost("mqtt://192.168.1.10"));
  failed += check("host: number over 255 refused", !mqttValidHost("192.168.1.256"));
  failed += check("host: three parts refused", !mqttValidHost("192.168.1"));
  failed += check("host: port in the address refused", !mqttValidHost("192.168.1.10:1883"));
  failed += check("port: 1883 and 8883", mqttValidPort(1883) && mqttValidPort(8883));
  failed += check("port: 0 and 65536 refused", !mqttValidPort(0) && !mqttValidPort(65536));
  return failed;
}

int testTopics() {
  int failed = 0;
  failed += check("topic: empty means automatic", mqttValidTopic(""));
  failed += check("topic: two parts", mqttValidTopic("usp-mini/kitchen_1"));
  failed += check("topic: + refused", !mqttValidTopic("usp/+"));
  failed += check("topic: # refused", !mqttValidTopic("usp/#"));
  failed += check("topic: leading / refused", !mqttValidTopic("/usp"));
  failed += check("topic: trailing / refused", !mqttValidTopic("usp/"));
  failed += check("topic: empty part refused", !mqttValidTopic("usp//a"));
  failed += check("topic: space refused", !mqttValidTopic("usp mini"));
  failed += check("topic: 48 characters", mqttValidTopic(std::string(48, 'a').c_str()));
  failed += check("topic: 49 characters refused", !mqttValidTopic(std::string(49, 'a').c_str()));
  failed += check("user: empty allowed", mqttValidCredential("", kMqttUserSize));
  failed += check("user: UTF-8 allowed", mqttValidCredential("панель", kMqttUserSize));
  failed += check("password: control code refused", !mqttValidCredential("a\nb", kMqttPassSize));
  failed += check("password: 64 bytes", mqttValidCredential(std::string(64, 'x').c_str(), kMqttPassSize));
  failed += check("password: 65 bytes refused", !mqttValidCredential(std::string(65, 'x').c_str(), kMqttPassSize));
  return failed;
}

int testNames() {
  int failed = 0;
  char id[kMqttIdSize];
  mqttPanelId(kMac, "ultra", id);
  failed += check("panel id from the MAC", !std::strcmp(id, "usp_ultra_0200004d5e6f"));
  char base[kMqttTopicSize];
  mqttDefaultBase(kMac, "ultra", base);
  failed += check("automatic base topic", !std::strcmp(base, "usp-mini/ultra-4d5e6f"));
  failed += check("automatic base topic is a valid topic", mqttValidTopic(base));
  char topic[kMqttTopicMax];
  failed += check("state topic", mqttTopic(base, "state", topic, sizeof(topic)) &&
                  !std::strcmp(topic, "usp-mini/ultra-4d5e6f/state"));
  failed += check("topic that does not fit", !mqttTopic(base, "state", topic, 10));
  failed += check("discovery topic", mqttDiscoveryTopic(id, 2, topic, sizeof(topic)) &&
                  !std::strcmp(topic, "homeassistant/sensor/usp_ultra_0200004d5e6f/heap/config"));
  return failed;
}

// Same count of { and }, and of [ and ]: a cut message would break this.
bool balanced(const char* s) {
  int braces = 0, brackets = 0;
  for (; *s; ++s) {
    braces += (*s == '{') - (*s == '}');
    brackets += (*s == '[') - (*s == ']');
  }
  return braces == 0 && brackets == 0;
}

int testDiscovery() {
  int failed = 0;
  char base[kMqttTopicSize];
  std::memset(base, 'a', sizeof(base) - 1);   // the longest base topic
  base[sizeof(base) - 1] = 0;
  const std::string host(31, 'h');            // the longest network name
  const MqttDevice d{"usp_ultra_0200004d5e6f", host.c_str(), "esp8266-noshelly-touch",
                     "0.6.10-dev10", "http://255.255.255.255/"};
  char json[kMqttPayloadMax];
  bool allFit = true;
  for (size_t i = 0; i < kMqttSensorCount; ++i) {
    const size_t n = mqttDiscoveryJson(i, d, base, json, sizeof(json));
    allFit = allFit && n > 0 && n < kMqttPayloadMax && n == std::strlen(json) && balanced(json);
  }
  failed += check("every discovery message fits 512 bytes", allFit);
  mqttDiscoveryJson(1, d, "usp-mini/x", json, sizeof(json));
  failed += check("discovery: unique id", std::strstr(json, "\"uniq_id\":\"usp_ultra_0200004d5e6f_rssi\""));
  failed += check("discovery: unit and class", std::strstr(json, "\"unit_of_meas\":\"dBm\"") &&
                  std::strstr(json, "\"dev_cla\":\"signal_strength\""));
  failed += check("discovery: availability topic", std::strstr(json, "\"avty_t\":\"~/availability\""));
  failed += check("discovery: whole message", !std::strcmp(json, (std::string(
      "{\"~\":\"usp-mini/x\",\"uniq_id\":\"usp_ultra_0200004d5e6f_rssi\",\"stat_t\":\"~/state\","
      "\"val_tpl\":\"{{value_json.rssi}}\",\"avty_t\":\"~/availability\",\"name\":\"Wi-Fi signal\","
      "\"unit_of_meas\":\"dBm\",\"dev_cla\":\"signal_strength\",\"stat_cla\":\"measurement\","
      "\"ent_cat\":\"diagnostic\",\"dev\":{\"ids\":[\"usp_ultra_0200004d5e6f\"],\"name\":\"") +
      host + "\",\"mf\":\"USP Mini\",\"mdl\":\"esp8266-noshelly-touch\",\"sw\":\"0.6.10-dev10\","
      "\"cu\":\"http://255.255.255.255/\"}}").c_str()));
  mqttDiscoveryJson(0, d, "usp-mini/x", json, sizeof(json));
  failed += check("discovery: alert has no unit", !std::strstr(json, "unit_of_meas") &&
                  !std::strstr(json, "ent_cat"));
  failed += check("discovery: too small buffer gives 0",
                  mqttDiscoveryJson(0, d, base, json, 100) == 0);
  bool cut = true;   // every buffer one byte too small, and smaller, gives 0
  const size_t full = mqttDiscoveryJson(1, d, base, json, sizeof(json));
  for (size_t cap = 1; cap <= full; ++cap) cut = cut && mqttDiscoveryJson(1, d, base, json, cap) == 0;
  failed += check("discovery: no cut message at any smaller size", cut && full > 0);
  failed += check("discovery: unknown sensor number gives 0",
                  mqttDiscoveryJson(kMqttSensorCount, d, base, json, sizeof(json)) == 0);
  return failed;
}

int testState() {
  int failed = 0;
  MqttState st;
  st.alert = "clear";
  st.rssi = -52;
  st.heap = 29000;
  st.uptime = 86400;
  st.alertLateMs = 120;
  st.brightness = 60;
  st.version = "0.6.1";
  char json[192];
  mqttStateJson(st, json, sizeof(json));
  failed += check("state message", !std::strcmp(json,
      "{\"alert\":\"clear\",\"rssi\":-52,\"heap\":29000,\"uptime\":86400,"
      "\"alert_late_ms\":120,\"brightness\":60,\"fw\":\"0.6.1\"}"));
  st.alert = "stale-active";
  st.heap = st.uptime = st.alertLateMs = 4294967295u;
  st.brightness = 100;
  st.version = "0.6.10-dev10";
  failed += check("largest state message fits", mqttStateJson(st, json, sizeof(json)) > 0);
  bool keys = true;   // every announced sensor is in the state message
  for (const char* name : kMqttSensorKeys) {
    const std::string key = std::string("\"") + name + "\":";
    keys = keys && std::strstr(json, key.c_str());
  }
  failed += check("state has every announced sensor", keys);
  failed += check("too small buffer gives 0", mqttStateJson(st, json, 20) == 0);
  return failed;
}

// The controls of issue 108, phase 4: topics and configs (MiniMqttHa.h).
int testControls() {
  int failed = 0;
  const char* id = "usp_ultra_0200004d5e6f";
  char topic[kMqttTopicMax];
  failed += check("controls follow the sensors",
                  kMqttDiscoveryCount == kMqttSensorCount + 3 && !mqttIsControl(kMqttSensorCount - 1) &&
                  mqttIsControl(kMqttSensorCount) && !mqttIsControl(kMqttDiscoveryCount));
  failed += check("brightness topic",
                  mqttDiscoveryTopic(id, kMqttSensorCount, topic, sizeof(topic)) &&
                  !std::strcmp(topic, "homeassistant/number/usp_ultra_0200004d5e6f/brightness/config"));
  failed += check("screen topic",
                  mqttDiscoveryTopic(id, kMqttSensorCount + 1, topic, sizeof(topic)) &&
                  !std::strcmp(topic, "homeassistant/select/usp_ultra_0200004d5e6f/screen/config"));
  failed += check("message topic",
                  mqttDiscoveryTopic(id, kMqttSensorCount + 2, topic, sizeof(topic)) &&
                  !std::strcmp(topic, "homeassistant/notify/usp_ultra_0200004d5e6f/notice/config"));
  failed += check("no topic past the last",
                  !mqttDiscoveryTopic(id, kMqttDiscoveryCount, topic, sizeof(topic)));
  // The longest settings: a base topic of 48 characters, a long name and
  // version, and every screen name.
  const std::string base(48, 'b');
  const MqttDevice d{id, "usp-ultra-4d5e6f-livingroom-xx", "esp8266-noshelly-nopower",
                     "0.6.10-dev10", "http://255.255.255.255/"};
  const char* options = "\"time\",\"weather\",\"power\",\"voltage\",\"currency\",\"crypto\","
                        "\"svitlobot\",\"fuel\",\"weather2\",\"world\",\"sports\",\"diag\",\"widgets\"";
  char json[kMqttPayloadMax];
  bool fit = true;
  for (size_t i = kMqttSensorCount; i < kMqttDiscoveryCount; ++i)
    fit = fit && mqttControlJson(i, d, base.c_str(), options, json, sizeof(json)) > 0;
  failed += check("largest control configs fit", fit);
  mqttControlJson(kMqttSensorCount, d, "usp-mini/x", options, json, sizeof(json));
  failed += check("brightness config",
                  !std::strcmp(json,
                      "{\"~\":\"usp-mini/x\",\"uniq_id\":\"usp_ultra_0200004d5e6f_ctl0\","
                      "\"cmd_t\":\"~/set\",\"avty_t\":\"~/availability\",\"name\":\"Brightness\","
                      "\"cmd_tpl\":\"{\\\"brightness\\\":{{value|int}}}\",\"stat_t\":\"~/state\","
                      "\"val_tpl\":\"{{value_json.brightness}}\",\"min\":0,\"max\":100,"
                      "\"unit_of_meas\":\"%\",\"dev\":{\"ids\":[\"usp_ultra_0200004d5e6f\"]}}"));
  mqttControlJson(kMqttSensorCount + 1, d, "usp-mini/x", "\"time\",\"diag\"", json, sizeof(json));
  failed += check("screen config has the options and template",
                  std::strstr(json, "\"options\":[\"time\",\"diag\"]") &&
                  std::strstr(json, "\"cmd_tpl\":\"{\\\"screen\\\":\\\"{{value}}\\\"}\""));
  mqttControlJson(kMqttSensorCount + 2, d, "usp-mini/x", options, json, sizeof(json));
  failed += check("message config sends JSON-safe text",
                  std::strstr(json, "\"cmd_tpl\":\"{\\\"notice\\\":{{value|tojson}}}\"") &&
                  std::strstr(json, "\"name\":\"Message\""));
  failed += check("a sensor index is not a control",
                  mqttControlJson(0, d, "usp-mini/x", options, json, sizeof(json)) == 0);
  failed += check("too small buffer gives 0",
                  mqttControlJson(kMqttSensorCount, d, "usp-mini/x", options, json, 100) == 0);
  return failed;
}

int testProblems() {
  int failed = 0;
  char text[48];
  mqttProblemText(MqttProblem::None, text, sizeof(text));
  failed += check("no problem: empty text", text[0] == 0);
  mqttProblemText(mqttRefusal(4), text, sizeof(text));
  failed += check("refusal 4 names the password", std::strstr(text, "password") != nullptr);
  failed += check("refusal 0 is no problem", mqttRefusal(0) == MqttProblem::None);
  failed += check("unknown refusal code", mqttRefusal(9) == MqttProblem::Refused);
  bool fit = true;   // every text fits the status buffer of 48 bytes
  for (int i = 1; i <= int(MqttProblem::AlertMemory); ++i) {
    char big[96];
    mqttProblemText(MqttProblem(i), big, sizeof(big));
    fit = fit && big[0] && std::strlen(big) < sizeof(text);
  }
  failed += check("every problem has a text under 48 bytes", fit);
  return failed;
}

int testRetry() {
  int failed = 0;
  failed += check("retry: first wait 5 s", mqttRetryMs(1, 0) == 5000);
  failed += check("retry: then 10 s", mqttRetryMs(2, 0) == 10000);
  failed += check("retry: at most 60 s", mqttRetryMs(20, 0) == 60000);
  failed += check("retry: spread at most a quarter", mqttRetryMs(20, 0xFFFFFFFF) <= 75000);
  failed += check("retry: 255 failures do not overflow", mqttRetryMs(255, 7) >= 60000);
  return failed;
}
}  // namespace

static int testDiscoveryCapacity() {
  char id[kMqttIdSize];
  memset(id, 'x', sizeof(id) - 1);
  id[sizeof(id) - 1] = 0;
  int failed = 0;
  for (size_t i = 0; i < kMqttDiscoveryCount; ++i) {
    char topic[kMqttTopicMax], reference[112];
    failed += check("maximum ID discovery topic fits",
        mqttDiscoveryTopic(id, i, topic, sizeof(topic)) &&
        mqttDiscoveryTopic(id, i, reference, sizeof(reference)) && !strcmp(topic, reference));
  }
  return failed;
}

int main() {
  int failed = testHosts() + testTopics() + testNames() + testDiscovery() + testState() +
               testControls() + testProblems() + testRetry() + testDiscoveryCapacity();
  std::printf("%s: %d failed\n", failed ? "FAIL" : "PASS", failed);
  return failed ? 1 : 0;
}
