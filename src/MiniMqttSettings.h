// MiniMqttSettings.h — the saved MQTT / Home Assistant settings and their
// JSON form.
//
// JSON: "mqtt", {"enabled", "host", "port", "user", "pass", "topic",
// "discovery", "widgetTopic", "commands"}. Like the other secrets, the password reaches the config
// file and the full settings copy, never the web API or the usual export
// (those only say "passSet"). Uses only ArduinoJson, so the rules are
// checked on a computer (tests/test_mqtt_settings.cpp).
#pragma once
#include <ArduinoJson.h>
#include "MiniFlashText.h"   // USP_KEY(): JSON keys kept in flash
#include <string.h>
#include "MiniJsonText.h"
#include "MiniMqttHa.h"
#include "MiniMqttPacket.h"   // USP_MINI_MQTT_WIDGETS

// Off by default. When on, the panel connects to a broker in the home
// network and reports its own state there (MiniMqtt.h).

// The flag USP_MINI_MQTT_WIDGETS (the "Home server" topic): MiniMqttPacket.h.

struct MqttSettings {
  bool     enabled;
  bool     discovery;                       // announce the panel to Home Assistant
  uint16_t port;
  char     host[uspmini::kMqttHostSize];    // broker IPv4 address
  char     user[uspmini::kMqttUserSize];    // "" = no user name
  char     pass[uspmini::kMqttPassSize];
  char     topic[uspmini::kMqttTopicSize];  // "" = automatic base topic
#if USP_MINI_MQTT_WIDGETS
  // Exact topic with the values of the "Home server" screen; "" = none.
  char     widgetTopic[uspmini::kMqttTopicSize];
  // Take the commands of MiniMqttCommand.h on "<base>/set" (off by default).
  bool     commands;
#endif
  // Changes with every accepted change, so the connection is opened again
  // with the new values. Not saved.
  uint16_t revision = 0;

  void setDefaults() {
    enabled = false;
    discovery = true;
    port = uspmini::kMqttDefaultPort;
    host[0] = user[0] = pass[0] = topic[0] = 0;
#if USP_MINI_MQTT_WIDGETS
    widgetTopic[0] = 0;
    commands = false;
#endif
  }

  /** Writes the settings; the password only with `includeSecrets`. */
  void toJson(JsonObject o, bool includeSecrets) const {
    o[USP_KEY("enabled")] = enabled;
    o[USP_KEY("host")] = host;
    o[USP_KEY("port")] = port;
    o[USP_KEY("user")] = user;
    o[USP_KEY("passSet")] = pass[0] != 0;
    if (includeSecrets) o[USP_KEY("pass")] = pass;
    o[USP_KEY("topic")] = topic;
    o[USP_KEY("discovery")] = discovery;
#if USP_MINI_MQTT_WIDGETS
    o[USP_KEY("widgetTopic")] = widgetTopic;
    o[USP_KEY("commands")] = commands;
#endif
  }

  /**
   * True for an "mqtt" object fromJson() takes. It is checked as a whole:
   * one wrong value and nothing of it is taken. Every key may be left out
   * (it then keeps the stored value).
   */
  static bool valid(JsonObjectConst o) {
    if (o.isNull()) return false;
    // "commands" is checked in every build: one without commands ignores it.
    for (const char* k : {"enabled", "discovery", "removePass", "commands"})
      if (!o[k].isUnbound() && !o[k].is<bool>()) return false;
    if (!o[USP_KEY("port")].isUnbound() &&
        !(o[USP_KEY("port")].is<long>() && uspmini::mqttValidPort(o[USP_KEY("port")].as<long>()))) return false;
    return textOk(o[USP_KEY("host")], [](const char* s) { return !s[0] || uspmini::mqttValidHost(s); }) &&
           textOk(o[USP_KEY("user")], [](const char* s) {
             return uspmini::mqttValidCredential(s, uspmini::kMqttUserSize); }) &&
           textOk(o[USP_KEY("pass")], [](const char* s) {
             return uspmini::mqttValidCredential(s, uspmini::kMqttPassSize); }) &&
           textOk(o[USP_KEY("topic")], uspmini::mqttValidTopic) &&
           // A build without the Home server topic ignores this key.
           (!USP_MINI_MQTT_WIDGETS || textOk(o[USP_KEY("widgetTopic")], uspmini::mqttValidTopic));
  }

  /**
   * Takes a checked "mqtt" object. A missing or empty "pass" keeps the
   * stored password (the web page never receives it); "removePass": true
   * deletes it.
   */
  bool fromJson(JsonObjectConst o) {
    if (!valid(o)) return false;
    const MqttSettings before = *this;
    enabled = o[USP_KEY("enabled")] | enabled;
    discovery = o[USP_KEY("discovery")] | discovery;
    port = uint16_t(o[USP_KEY("port")] | long(port));
    if (o[USP_KEY("host")].is<const char*>()) uspmini::copyText(host, o[USP_KEY("host")]);
    if (o[USP_KEY("user")].is<const char*>()) uspmini::copyText(user, o[USP_KEY("user")]);
    if (o[USP_KEY("topic")].is<const char*>()) uspmini::copyText(topic, o[USP_KEY("topic")]);
#if USP_MINI_MQTT_WIDGETS
    if (o[USP_KEY("widgetTopic")].is<const char*>()) uspmini::copyText(widgetTopic, o[USP_KEY("widgetTopic")]);
    commands = o[USP_KEY("commands")] | commands;
#endif
    const char* newPass = o[USP_KEY("pass")] | "";
    if (newPass[0]) uspmini::copyText(pass, o[USP_KEY("pass")]);
    else if (o[USP_KEY("removePass")] | false) pass[0] = 0;
    // The page sends all settings with every save: only a real change
    // opens the broker connection again.
    if (!same(before)) ++revision;
    return true;
  }

  /** True when both hold the same MQTT settings. */
  bool same(const MqttSettings& b) const {
    return enabled == b.enabled && discovery == b.discovery && port == b.port &&
           !strcmp(host, b.host) && !strcmp(user, b.user) &&
           !strcmp(pass, b.pass) && !strcmp(topic, b.topic)
#if USP_MINI_MQTT_WIDGETS
           && !strcmp(widgetTopic, b.widgetTopic) && commands == b.commands
#endif
           ;
  }

 private:
  // True when the text value `v` is left out, or is a text without a zero
  // byte inside that passes `ok` (the checks also limit its length).
  static bool textOk(JsonVariantConst v, bool (*ok)(const char*)) {
    if (v.isUnbound()) return true;
    const auto text = v.as<JsonString>();
    return v.is<const char*>() && strlen(text.c_str()) == text.size() && ok(text.c_str());
  }
};
