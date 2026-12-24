// MiniMqttCommand.h — the few commands Home Assistant may give the panel
// over MQTT (issue 108, phase 4).
//
// Off by default ("commands" on the MQTT tab). When on, the panel listens
// to one more exact topic, "<base>/set", for example
// "usp-mini/ultra-d85812/set". Each message there is one small JSON text
// with exactly one command from this fixed list:
//
//   {"brightness":40}            backlight 0 to 100 %, until the panel
//                                restarts or the settings are saved
//   {"screen":"weather"}         show that screen now for one turn, as
//                                /api/screen page=... (it must be on)
//   {"notice":"Text","sec":15}   a short message, as on the screen topic
//                                (MiniNotice.h: the same limits)
//
// Nothing else is taken: no restart, no update, no settings, no Wi-Fi.
// A text with any other field is refused as a whole, so a typing mistake
// is never half carried out. Retained messages are skipped by the session
// (MiniMqttSession.h): an old command is never carried out after a
// reconnect. Alerts come first: the backlight is raised during an alert
// whatever was asked (main.cpp), a screen asked for gives way to an alert
// as on the web page, and messages follow MiniNotice.h.
//
// Home Assistant learns these commands by MQTT discovery (MiniMqttHa.h):
// a number "Brightness", a select "Show screen" and a notify entity
// "Message", all sending to <base>/set.
//
// Plain C++ without the chip: tested on a computer
// (tests/test_mqtt_command.cpp).
#pragma once
#include <ArduinoJson.h>
#include <stdint.h>
#include "MiniNotice.h"
#include "MiniMqttHa.h"
#include "MiniRotation.h"   // Page, pageByName()

namespace uspmini {

/** Which command a text holds. */
enum class MqttCommandKind : uint8_t { Brightness, Screen, Notice };

/**
 * Why a command was refused. Its numbers share one byte with WidgetError
 * and NoticeError (the reason kept for the status), so they start at 128.
 */
enum class MqttCommandError : uint8_t {
  None = 0,
  Unknown = 128,  // no command, more than one, or a field not on the list
  Brightness,     // "brightness": not a whole number from 0 to 100
  Screen,         // "screen": not the name of a screen of this build
};
static_assert(uint8_t(NoticeError::NoMemory) < uint8_t(MqttCommandError::Unknown),
              "command and notice reasons must not share a number");

/** A command as it was read. */
struct MqttCommand {
  MqttCommandKind kind = MqttCommandKind::Brightness;
  uint8_t brightness = 0;    // Brightness: 0..100 %
  Page page = Page::Time;    // Screen
  Notice notice{};           // Notice
};

/** True when `key` is a field that only a message has beside its text. */
inline bool mqttNoticeField(const char* key) {
  return USP_TEXT_IS(key, "sec") || USP_TEXT_IS(key, "id") ||
         USP_TEXT_IS(key, "priority") || USP_TEXT_IS(key, "ttl");
}

/**
 * True when every field of `root` is one this list knows: the three
 * commands, and the fields that belong to a message.
 */
inline bool mqttCommandFieldsKnown(JsonObjectConst root) {
  for (JsonPairConst field : root) {
    const char* key = field.key().c_str();
    if (!USP_TEXT_IS(key, "brightness") && !USP_TEXT_IS(key, "screen") &&
        !USP_TEXT_IS(key, "notice") && !mqttNoticeField(key))
      return false;
  }
  return true;
}

/**
 * Which command `root` holds; false when it holds none or more than one.
 * The fields of a message (mqttNoticeField()) belong to a message only.
 */
inline bool mqttCommandKind(JsonObjectConst root, MqttCommandKind& kind) {
  const bool brightness = !root[USP_KEY("brightness")].isUnbound();
  const bool screen = !root[USP_KEY("screen")].isUnbound();
  const bool notice = !root[USP_KEY("notice")].isUnbound();
  if (int(brightness) + int(screen) + int(notice) != 1) return false;
  if (!notice && root.size() != 1) return false;
  kind = brightness ? MqttCommandKind::Brightness :
         screen ? MqttCommandKind::Screen : MqttCommandKind::Notice;
  return true;
}

/** Read the JSON object `root` into `out`. */
inline uint8_t readMqttCommand(JsonObjectConst root, MqttCommand& out) {
  if (!mqttCommandFieldsKnown(root) || !mqttCommandKind(root, out.kind))
    return uint8_t(MqttCommandError::Unknown);
  if (out.kind == MqttCommandKind::Notice) return uint8_t(readNotice(root, out.notice));
  if (out.kind == MqttCommandKind::Screen) {
    const char* name = root[USP_KEY("screen")].as<const char*>();
    return name && pageByName(name, out.page) ? 0 : uint8_t(MqttCommandError::Screen);
  }
  const JsonVariantConst level = root[USP_KEY("brightness")];
  if (level.isNull()) return uint8_t(MqttCommandError::Brightness);
  return readWidgetWhole(level, out.brightness, 0, 100, uint8_t(0))
             ? 0 : uint8_t(MqttCommandError::Brightness);
}

/**
 * Writes the screen names of this build as a JSON list without the
 * brackets ("\"time\",\"weather\",..."), for the "Show screen" control.
 *
 * @return false when they do not fit into `cap` bytes.
 */
inline bool mqttScreenOptions(char* out, size_t cap) {
  size_t used = 0;
  Page page;
  for (uint8_t i = 0; namedPage(i, page); ++i) {
    const int n = USP_SNPRINTF(out + used, cap - used, "%s\"%s\"", used ? "," : "",
                               pageName(page));
    if (n <= 0 || size_t(n) >= cap - used) return false;
    used += size_t(n);
  }
  return used > 0;
}

// Write screen options directly into the discovery payload.
inline bool mqttScreenControlFields(char* out, size_t cap, size_t& used) {
  if (!mqttAdded(USP_SNPRINTF(out + used, cap - used,
      "\"name\":\"Show screen\",\"cmd_tpl\":\"{\\\"screen\\\":\\\"{{value}}\\\"}\","
      "\"options\":[%s", ""), cap, used)) return false;
  if (!mqttScreenOptions(out + used, cap - used)) return false;
  used += strlen(out + used);
  return mqttAdded(USP_SNPRINTF(out + used, cap - used, "],%s", ""), cap, used);
}

}  // namespace uspmini
