// MiniMqttHa.h — names, topics and messages of the MQTT / Home Assistant
// report.
//
// The panel publishes, under one base topic (for example
// "usp-mini/ultra-d85812"):
//   <base>/availability  "online" / "offline" (retained; "offline" is also
//                        the last will the broker sends if the panel vanishes)
//   <base>/state         a small JSON with the panel's own readings
// and, when Home Assistant discovery is on, one retained config message per
// reading under "homeassistant/sensor/<panel id>/<reading>/config", so Home
// Assistant adds the panel as a device by itself. With commands switched on
// (issue 108, phase 4) it also announces three controls that send to
// <base>/set: the brightness (a number), the screen to show (a select) and
// a short message (a notify entity); see MiniMqttCommand.h.
//
// No Arduino dependency: tested on a computer (tests/test_mqtt_ha.cpp).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "MiniFlashText.h"   // USP_SNPRINTF: format texts kept in flash
#include "MiniShelly.h"      // validShellyHost(): the IPv4 address check
#include "MiniMqttPacket.h"  // kMqttListenBuilt: builds that can take commands

namespace uspmini {

// Sizes of the settings texts, with the end mark.
constexpr size_t kMqttHostSize = 16;    // broker IPv4 address
constexpr size_t kMqttUserSize = 33;
constexpr size_t kMqttPassSize = 65;
constexpr size_t kMqttTopicSize = 49;   // base topic
constexpr uint16_t kMqttDefaultPort = 1883;
// Panel id: "usp_" + model word (up to 5) + "_" + 12 hex digits.
constexpr size_t kMqttIdSize = 24;
// Largest JSON text the panel publishes (one discovery config).
constexpr size_t kMqttPayloadMax = 512;
constexpr const char kMqttDiscoveryPrefix[] = "homeassistant";
// Longest discovery topic: prefix + maximum ID + longest sensor suffix.
constexpr size_t kMqttTopicMax = sizeof(kMqttDiscoveryPrefix) - 1 +
    kMqttIdSize - 1 + sizeof("/sensor//alert_late_ms/config");

inline bool mqttAlnum(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

/**
 * True for a broker address the panel can use: an IPv4 address such as
 * "192.168.1.10". Names are not taken: looking a name up can wait longer
 * than an alert check allows.
 */
inline bool mqttValidHost(const char* s) { return validShellyHost(s); }

/**
 * True for a base topic: parts of letters, digits, "-" and "_" joined by
 * single "/", up to 48 characters. No "+" or "#" (they are wildcards in
 * MQTT), no leading or trailing "/". An empty topic is allowed here: it
 * means "use the automatic one" (see mqttDefaultBase).
 */
inline bool mqttValidTopic(const char* s) {
  const size_t n = s ? strlen(s) : 0;
  if (!s || n >= kMqttTopicSize) return false;
  if (!n) return true;
  if (s[0] == '/' || s[n - 1] == '/') return false;
  for (size_t i = 0; i < n; ++i) {
    const char c = s[i];
    if (c == '/' && s[i + 1] == '/') return false;
    if (!mqttAlnum(c) && c != '-' && c != '_' && c != '/') return false;
  }
  return true;
}

/**
 * True for a user name or password: printable characters without control
 * codes, shorter than `size` bytes. UTF-8 letters are allowed. Empty is
 * allowed (no user name / keep the stored password).
 */
inline bool mqttValidCredential(const char* s, size_t size) {
  if (!s) return false;
  const size_t n = strlen(s);
  if (n >= size) return false;
  for (size_t i = 0; i < n; ++i) {
    const uint8_t c = uint8_t(s[i]);
    if (c < 0x20 || c == 0x7F) return false;
  }
  return true;
}

/** True for a usable broker port (1..65535). */
inline bool mqttValidPort(long port) { return port >= 1 && port <= 65535; }

/**
 * Panel id that does not change when the panel is renamed: "usp_<model>_"
 * and the 12 hex digits of its Wi-Fi MAC address, for example
 * "usp_ultra_ec64c9d85812". Used as MQTT client name and as the Home
 * Assistant device id.
 */
inline void mqttPanelId(const uint8_t mac[6], const char* model, char (&out)[kMqttIdSize]) {
  USP_SNPRINTF(out, sizeof(out), "usp_%.5s_%02x%02x%02x%02x%02x%02x", model,
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

/**
 * Automatic base topic: "usp-mini/<model>-<last 6 hex of the MAC>", for
 * example "usp-mini/ultra-d85812" (the same tail as the network name).
 */
inline void mqttDefaultBase(const uint8_t mac[6], const char* model,
                            char (&out)[kMqttTopicSize]) {
  USP_SNPRINTF(out, sizeof(out), "usp-mini/%.5s-%02x%02x%02x", model, mac[3], mac[4], mac[5]);
}

/**
 * Joins `base` and `leaf` with "/" into `out`.
 *
 * @return false when the result does not fit (nothing usable in `out`).
 */
inline bool mqttTopic(const char* base, const char* leaf, char* out, size_t cap) {
  const int n = USP_SNPRINTF(out, cap, "%s/%s", base, leaf);
  return n > 0 && size_t(n) < cap;
}

// The panel readings shown in Home Assistant as sensors: the JSON keys of
// the state message, in the order they are announced. Keep in step with
// mqttSensorFields() and mqttStateJson().
constexpr const char* kMqttSensorKeys[] = {"alert", "rssi", "heap", "uptime", "alert_late_ms"};
constexpr size_t kMqttSensorCount = sizeof(kMqttSensorKeys) / sizeof(kMqttSensorKeys[0]);

/** Who the panel is, for the Home Assistant device card. */
struct MqttDevice {
  const char* id;       // mqttPanelId()
  const char* hostname; // network name, e.g. "usp-ultra-d85812"
  const char* model;    // firmware variant, e.g. "esp8266-noshelly"
  const char* version;  // firmware version
  const char* url;      // settings page, e.g. "http://192.168.1.50/"
};

// The controls (issue 108, phase 4) follow the sensors in the list of
// discovery messages: brightness, screen and message. Builds that cannot
// take commands (no USP_MINI_MQTT_WIDGETS) announce none of them.
constexpr size_t kMqttControlCount = 3;
constexpr size_t kMqttDiscoveryCount =
    kMqttSensorCount + (kMqttListenBuilt ? kMqttControlCount : 0);

/** True when discovery message `index` is one of the controls. */
constexpr bool mqttIsControl(size_t index) {
  return index >= kMqttSensorCount && index < kMqttDiscoveryCount;
}

/**
 * Topic of discovery message number `index`: a sensor, or a control. The
 * texts of the controls are in the format strings, so on the ESP8266 they
 * stay in flash and take no RAM.
 */
inline bool mqttDiscoveryTopic(const char* id, size_t index, char* out, size_t cap) {
  int n = -1;
  if (index < kMqttSensorCount)
    n = USP_SNPRINTF(out, cap, "%s/sensor/%s/%s/config", kMqttDiscoveryPrefix, id,
                     kMqttSensorKeys[index]);
  else if (index == kMqttSensorCount && mqttIsControl(index))
    n = USP_SNPRINTF(out, cap, "%s/number/%s/brightness/config", kMqttDiscoveryPrefix, id);
  else if (index == kMqttSensorCount + 1 && mqttIsControl(index))
    n = USP_SNPRINTF(out, cap, "%s/select/%s/screen/config", kMqttDiscoveryPrefix, id);
  else if (index == kMqttSensorCount + 2 && mqttIsControl(index))
    n = USP_SNPRINTF(out, cap, "%s/notify/%s/notice/config", kMqttDiscoveryPrefix, id);
  return n > 0 && size_t(n) < cap;
}

/**
 * Writes the part of a discovery config that differs per sensor: its name
 * in Home Assistant (English), unit, device class and whether it is a
 * diagnostic value. `end` is the JSON text that follows it.
 *
 * @return what snprintf returns (the length the text needs).
 */
inline int mqttSensorFields(size_t index, const char* end, char* out, size_t cap) {
  // A measured diagnostic value with a unit and a device class.
#define USP_MQTT_MEASURED(name, unit, kind)                                      \
  USP_SNPRINTF(out, cap, "\"name\":\"" name "\",\"unit_of_meas\":\"" unit        \
               "\",\"dev_cla\":\"" kind "\",\"stat_cla\":\"measurement\","       \
               "\"ent_cat\":\"diagnostic\"%s", end)
  switch (index) {
    case 0: return USP_SNPRINTF(out, cap, "\"name\":\"Air raid alert\"%s", end);
    case 1: return USP_MQTT_MEASURED("Wi-Fi signal", "dBm", "signal_strength");
    case 2: return USP_MQTT_MEASURED("Free memory", "B", "data_size");
    case 3: return USP_MQTT_MEASURED("Uptime", "s", "duration");
    case 4: return USP_MQTT_MEASURED("Longest alert check delay", "ms", "duration");
    default: return -1;
  }
#undef USP_MQTT_MEASURED
}

/**
 * Writes the device part that ends every discovery config, with the
 * closing brace of the whole message.
 *
 * @return what snprintf returns (the length the text needs).
 */
inline int mqttDeviceJson(const MqttDevice& d, char* out, size_t cap) {
  return USP_SNPRINTF(out, cap,
      "\"dev\":{\"ids\":[\"%s\"],\"name\":\"%s\",\"mf\":\"USP Mini\",\"mdl\":\"%s\","
      "\"sw\":\"%s\",\"cu\":\"%s\"}}",
      d.id, d.hostname, d.model, d.version, d.url);
}

/**
 * Adds a part written by snprintf (`n` is what it returned) to the `used`
 * bytes of a buffer of `cap` bytes.
 *
 * @return false when it did not fit.
 */
inline bool mqttAdded(int n, size_t cap, size_t& used) {
  if (n <= 0 || size_t(n) >= cap - used) return false;
  used += size_t(n);
  return true;
}

/**
 * Writes the discovery config of sensor number `index` (Home Assistant
 * MQTT discovery, short key names) in three parts: the topics, the sensor
 * fields and the device. Texts come from the firmware and the checked
 * settings, which contain no quotes or backslashes, so nothing needs
 * escaping.
 *
 * @return the JSON length, or 0 when it does not fit into `cap` bytes.
 */
inline size_t mqttDiscoveryJson(size_t index, const MqttDevice& d, const char* base,
                                char* out, size_t cap) {
  if (index >= kMqttSensorCount) return 0;
  const char* key = kMqttSensorKeys[index];
  size_t used = 0;
  const bool fits =
      mqttAdded(USP_SNPRINTF(out, cap,
          "{\"~\":\"%s\",\"uniq_id\":\"%s_%s\",\"stat_t\":\"~/state\","
          "\"val_tpl\":\"{{value_json.%s}}\",\"avty_t\":\"~/availability\",",
          base, d.id, key, key), cap, used) &&
      mqttAdded(mqttSensorFields(index, ",", out + used, cap - used), cap, used) &&
      mqttAdded(mqttDeviceJson(d, out + used, cap - used), cap, used);
  return fits ? used : 0;
}

/**
 * Writes the part of a control's config that differs per control: name,
 * command template and, for the brightness, its range and state.
 * `options` is the JSON list of screen names for the screen control, for
 * example "\"time\",\"weather\"".
 *
 * @return what snprintf returns (the length the text needs).
 */
inline int mqttControlFields(size_t control, const char* options, char* out, size_t cap) {
  switch (control) {
    case 0:
      return USP_SNPRINTF(out, cap,
          "\"name\":\"Brightness\",\"cmd_tpl\":\"{\\\"brightness\\\":{{value|int}}}\","
          "\"stat_t\":\"~/state\",\"val_tpl\":\"{{value_json.brightness}}\","
          "\"min\":0,\"max\":100,\"unit_of_meas\":\"%%\",%s", "");
    case 1:
      return USP_SNPRINTF(out, cap,
          "\"name\":\"Show screen\",\"cmd_tpl\":\"{\\\"screen\\\":\\\"{{value}}\\\"}\","
          "\"options\":[%s],", options);
    case 2:
      return USP_SNPRINTF(out, cap,
          "\"name\":\"Message\",\"cmd_tpl\":\"{\\\"notice\\\":{{value|tojson}}}\",%s", "");
    default:
      return -1;
  }
}

/**
 * Writes the discovery config of discovery message `index` when it is a
 * control (mqttIsControl()): the command topic, the control fields and
 * the device id. Home Assistant sends the command as a small JSON text to
 * <base>/set (MiniMqttCommand.h).
 *
 * @return the JSON length, or 0 when it does not fit into `cap` bytes.
 */
template<typename WriteOptions>
inline size_t mqttControlJsonWith(size_t index, const MqttDevice& d, const char* base,
                              WriteOptions writeOptions, char* out, size_t cap) {
  if (!mqttIsControl(index)) return 0;
  const size_t control = index - kMqttSensorCount;
  size_t used = 0;
  const bool fits =
      mqttAdded(USP_SNPRINTF(out, cap,
          "{\"~\":\"%s\",\"uniq_id\":\"%s_ctl%u\",\"cmd_t\":\"~/set\","
          "\"avty_t\":\"~/availability\",",
          base, d.id, unsigned(control)), cap, used) &&
      writeOptions(control, out, cap, used) &&
      // Only the device id: Home Assistant joins the control to the device
      // the sensors already describe in full, and the message stays short.
      mqttAdded(USP_SNPRINTF(out + used, cap - used, "\"dev\":{\"ids\":[\"%s\"]}}", d.id),
                cap, used);
  return fits ? used : 0;
}

inline size_t mqttControlJson(size_t index, const MqttDevice& d, const char* base,
                              const char* options, char* out, size_t cap) {
  return mqttControlJsonWith(index, d, base,
      [options](size_t control, char* dst, size_t size, size_t& used) {
        return mqttAdded(mqttControlFields(control, options, dst + used, size - used), size, used);
      }, out, cap);
}

/** The panel readings sent in the state message. */
struct MqttState {
  const char* alert = "unknown";   // "clear", "active", "stale-active", "unknown", "off"
  int rssi = 0;                    // dBm
  uint32_t heap = 0;               // free memory, bytes
  uint32_t uptime = 0;             // seconds since start
  uint32_t alertLateMs = 0;        // largest delay of an alert check
  uint8_t brightness = 0;          // backlight level asked for, 0..100 %
  const char* version = "";
};

/**
 * Writes the state message, for example
 * {"alert":"clear","rssi":-52,"heap":29000,"uptime":86400,
 *  "alert_late_ms":120,"brightness":60,"fw":"0.6.1"}.
 * "brightness" is the state of the "Brightness" control (MiniMqttCommand.h).
 *
 * @return the JSON length, or 0 when it does not fit into `cap` bytes.
 */
inline size_t mqttStateJson(const MqttState& s, char* out, size_t cap) {
  const int n = USP_SNPRINTF(out, cap,
      "{\"alert\":\"%s\",\"rssi\":%d,\"heap\":%lu,\"uptime\":%lu,"
      "\"alert_late_ms\":%lu,\"brightness\":%u,\"fw\":\"%s\"}",
      s.alert, s.rssi, static_cast<unsigned long>(s.heap),
      static_cast<unsigned long>(s.uptime), static_cast<unsigned long>(s.alertLateMs),
      unsigned(s.brightness), s.version);
  return n > 0 && size_t(n) < cap ? size_t(n) : 0;
}

/**
 * Why the report is not online. The first six follow the return codes of
 * the broker's CONNECT answer (MQTT 3.1.1, table 3.1).
 */
enum class MqttProblem : uint8_t {
  None,
  RefusedVersion,   // 1
  RefusedName,      // 2
  Unavailable,      // 3
  RefusedLogin,     // 4: wrong user name or password
  RefusedAccess,    // 5
  Refused,          // another refusal code
  NoHost,
  WifiLost,
  NoMemory,
  Unreachable,
  SendFailed,
  BadAnswer,
  Lost,
  NoAnswer,
  Silent,
  AlertMemory,      // closed: an alert check had too little memory
};

/** The problem for a CONNECT answer code (0 = accepted). */
inline MqttProblem mqttRefusal(uint8_t code) {
  return code <= 5 ? MqttProblem(code) : MqttProblem::Refused;
}

/**
 * Writes the problem as a short English text for the status page, "" for
 * None. The texts stay in flash on the panel.
 */
inline void mqttProblemText(MqttProblem problem, char* out, size_t cap) {
#define USP_MQTT_SAY(text) USP_SNPRINTF(out, cap, text "%s", "")
  switch (problem) {
    case MqttProblem::None: USP_MQTT_SAY(""); break;
    case MqttProblem::RefusedVersion: USP_MQTT_SAY("broker refused: protocol version"); break;
    case MqttProblem::RefusedName: USP_MQTT_SAY("broker refused: client name"); break;
    case MqttProblem::Unavailable: USP_MQTT_SAY("broker unavailable"); break;
    case MqttProblem::RefusedLogin: USP_MQTT_SAY("broker refused: wrong user or password"); break;
    case MqttProblem::RefusedAccess: USP_MQTT_SAY("broker refused: not allowed"); break;
    case MqttProblem::Refused: USP_MQTT_SAY("broker refused"); break;
    case MqttProblem::NoHost: USP_MQTT_SAY("no broker address"); break;
    case MqttProblem::WifiLost: USP_MQTT_SAY("Wi-Fi connection lost"); break;
    case MqttProblem::NoMemory: USP_MQTT_SAY("not enough memory"); break;
    case MqttProblem::Unreachable: USP_MQTT_SAY("broker not reachable"); break;
    case MqttProblem::SendFailed: USP_MQTT_SAY("could not send to broker"); break;
    case MqttProblem::BadAnswer: USP_MQTT_SAY("unexpected answer from broker"); break;
    case MqttProblem::Lost: USP_MQTT_SAY("connection lost"); break;
    case MqttProblem::NoAnswer: USP_MQTT_SAY("no answer from broker"); break;
    case MqttProblem::Silent: USP_MQTT_SAY("broker stopped answering"); break;
    case MqttProblem::AlertMemory: USP_MQTT_SAY("paused: alert checks need the memory"); break;
  }
#undef USP_MQTT_SAY
}

/**
 * Wait before the next connection attempt after `failures` failed ones in
 * a row: 5, 10, 20, 40 seconds, then 60 seconds, plus up to a quarter more
 * taken from `noise` so many panels do not all retry at the same moment.
 */
inline uint32_t mqttRetryMs(uint8_t failures, uint32_t noise) {
  uint32_t base = 5000;
  for (uint8_t i = 1; i < failures && base < 60000; ++i) base *= 2;
  if (base > 60000) base = 60000;
  return base + noise % (base / 4 + 1);
}

}  // namespace uspmini
