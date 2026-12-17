// MiniMqtt.h — optional report of the panel's state to an MQTT broker and
// to Home Assistant.
//
// Off by default. When the owner turns it on in the web page (MQTT tab),
// the panel keeps one plain TCP connection to a broker in the home network
// and publishes:
//   - "online" / "offline" under <base>/availability;
//   - a small state message under <base>/state once a minute (alert state,
//     Wi-Fi signal, free memory, uptime, alert check delay);
//   - Home Assistant discovery messages, so the panel appears there as a
//     device with these sensors (can be switched off).
// Topics and messages: MiniMqttHa.h. Packets: MiniMqttPacket.h.
//
// Alerts always come first. Every step that may wait on the network (the
// connection, a message) starts only when it surely ends before the next
// alert check, the same rule as for the Shelly and SvitloBot requests.
// Reading the broker's answers never waits. The panel never takes commands
// over MQTT.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "config.h"
#include "MiniMqttHa.h"

struct Settings;

namespace uspmini {

/** Where the connection stands (shown in /api/status as "mqtt"). */
enum class MqttLink : uint8_t { Off, Waiting, Connecting, Online };

/** Text of a MqttLink for /api/status: "off", "waiting", "connecting", "online". */
const char* mqttLinkName(MqttLink link);

#if USP_MINI_MQTT
/**
 * The MQTT report. One object for the whole firmware (miniMqtt below);
 * service() is called from the main loop and does at most one step that
 * may wait on the network.
 */
class MiniMqtt {
 public:
  /** One step of the report; `settings` are the current panel settings. */
  void service(const Settings& settings);

  MqttLink link() const { return link_; }
  /** Writes the last problem in plain English, "" while all is well. */
  void errorText(char* out, size_t cap) const { mqttProblemText(problem_, out, cap); }
  uint16_t connects() const { return connects_; }   // accepted connections since start
  uint32_t sent() const { return sent_; }           // messages sent since start
  /** Seconds since the last message was sent, -1 before the first one. */
  int32_t lastSentAgeSec() const;

 private:
  void followSettings(const Settings& settings);
  void close(bool polite);
  void fail(MqttProblem why, uint32_t retryMs);
  void startConnect(const Settings& settings, uint32_t now);
  void readBroker(uint32_t now);
  void serviceOnline(const Settings& settings, uint32_t now);
  bool sendPacket(const uint8_t* data, size_t size);
  bool publish(const char* topic, const char* payload, size_t size, bool retain);
  bool publishLeaf(const char* leaf, const char* payload, bool retain);
  bool publishState();
  bool publishDiscovery(const Settings& settings, uint8_t index);
  void makeNames(const Settings& settings);

  struct Connection;              // the TCP client; exists only while in use
  Connection* conn_ = nullptr;
  MqttLink link_ = MqttLink::Off;
  MqttProblem problem_ = MqttProblem::None;
  uint16_t revision_ = 0xFFFF;    // settings revision the connection was made for
  uint8_t failures_ = 0;          // failed attempts in a row
  uint8_t pendingDiscovery_ = 0;  // next discovery message to send
  bool availabilityDue_ = false;
  bool pingOut_ = false;          // a ping waits for its answer
  uint32_t retryAt_ = 0;          // millis() of the next connection attempt
  uint32_t stepAt_ = 0;           // millis() of the CONNECT or the last ping
  uint32_t lastWriteAt_ = 0;
  uint32_t stateAt_ = 0;          // millis() of the last state message
  uint32_t sentAt_ = 0;
  uint16_t connects_ = 0;
  uint32_t sent_ = 0;
  char base_[kMqttTopicSize] = "";
  char id_[kMqttIdSize] = "";
};

extern MiniMqtt miniMqtt;
#endif  // USP_MINI_MQTT

}  // namespace uspmini
