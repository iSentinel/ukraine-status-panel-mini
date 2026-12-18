// MiniMqttSettings.h — the saved MQTT / Home Assistant settings and their
// JSON form.
//
// JSON: "mqtt", {"enabled", "host", "port", "user", "pass", "topic",
// "discovery", "widgetTopic"}. Like the other secrets, the password reaches the config
// file and the full settings copy, never the web API or the usual export
// (those only say "passSet"). Uses only ArduinoJson, so the rules are
// checked on a computer (tests/test_mqtt_settings.cpp).
#pragma once
#include <ArduinoJson.h>
#include <string.h>
#include "MiniJsonText.h"
#include "MiniMqttHa.h"

// Off by default. When on, the panel connects to a broker in the home
// network and reports its own state there (MiniMqtt.h).

// 1: the panel can also take the values of the "Home server" screen
// (MiniWidget.h) from one MQTT topic, "widgetTopic" (empty = off).
// -D USP_MINI_MQTT_WIDGETS=0: a build without it: no "widgetTopic" setting,
// no subscription, and the web page leaves out its field. Every build
// with -D USP_MINI_MQTT=0 or -D USP_MINI_WIDGETS=0 sets this to 0 too.
#ifndef USP_MINI_MQTT_WIDGETS
#define USP_MINI_MQTT_WIDGETS 1
#endif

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
#endif
  }

  /** Writes the settings; the password only with `includeSecrets`. */
  void toJson(JsonObject o, bool includeSecrets) const {
    o["enabled"] = enabled;
    o["host"] = host;
    o["port"] = port;
    o["user"] = user;
    o["passSet"] = pass[0] != 0;
    if (includeSecrets) o["pass"] = pass;
    o["topic"] = topic;
    o["discovery"] = discovery;
#if USP_MINI_MQTT_WIDGETS
    o["widgetTopic"] = widgetTopic;
#endif
  }

  /**
   * True for an "mqtt" object fromJson() takes. It is checked as a whole:
   * one wrong value and nothing of it is taken. Every key may be left out
   * (it then keeps the stored value).
   */
  static bool valid(JsonObjectConst o) {
    if (o.isNull()) return false;
    for (const char* k : {"enabled", "discovery", "removePass"})
      if (!o[k].isUnbound() && !o[k].is<bool>()) return false;
    if (!o["port"].isUnbound() &&
        !(o["port"].is<long>() && uspmini::mqttValidPort(o["port"].as<long>()))) return false;
    return textOk(o["host"], [](const char* s) { return !s[0] || uspmini::mqttValidHost(s); }) &&
           textOk(o["user"], [](const char* s) {
             return uspmini::mqttValidCredential(s, uspmini::kMqttUserSize); }) &&
           textOk(o["pass"], [](const char* s) {
             return uspmini::mqttValidCredential(s, uspmini::kMqttPassSize); }) &&
           textOk(o["topic"], uspmini::mqttValidTopic) &&
           textOk(o["widgetTopic"], uspmini::mqttValidTopic);
  }

  /**
   * Takes a checked "mqtt" object. A missing or empty "pass" keeps the
   * stored password (the web page never receives it); "removePass": true
   * deletes it.
   */
  bool fromJson(JsonObjectConst o) {
    if (!valid(o)) return false;
    const MqttSettings before = *this;
    enabled = o["enabled"] | enabled;
    discovery = o["discovery"] | discovery;
    port = uint16_t(o["port"] | long(port));
    if (o["host"].is<const char*>()) uspmini::copyText(host, o["host"]);
    if (o["user"].is<const char*>()) uspmini::copyText(user, o["user"]);
    if (o["topic"].is<const char*>()) uspmini::copyText(topic, o["topic"]);
#if USP_MINI_MQTT_WIDGETS
    if (o["widgetTopic"].is<const char*>()) uspmini::copyText(widgetTopic, o["widgetTopic"]);
#endif
    const char* newPass = o["pass"] | "";
    if (newPass[0]) uspmini::copyText(pass, o["pass"]);
    else if (o["removePass"] | false) pass[0] = 0;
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
           && !strcmp(widgetTopic, b.widgetTopic)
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
