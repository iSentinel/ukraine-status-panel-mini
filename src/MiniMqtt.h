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
// Topics and messages: MiniMqttHa.h. Packets: MiniMqttPacket.h. The steps
// and their time rules: MiniMqttSession.h.
//
// Alerts always come first: the connection is opened and a packet is sent
// only when that surely ends before the next alert check, the same rule as
// for the Shelly and SvitloBot requests. The panel never takes commands
// over MQTT.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "config.h"
#include "MiniMqttSession.h"

struct Settings;
struct MqttSettings;

namespace uspmini {

#if USP_MINI_MQTT
/**
 * The MQTT report. One object for the whole firmware (miniMqtt below);
 * service() is called from the main loop.
 */
class MiniMqtt {
 public:
  /** One step of the report; `settings` are the current panel settings. */
  void service(const Settings& settings);

  MqttLink link() const { return session_.link(); }
  /** Writes the last problem in plain English, "" while all is well. */
  void errorText(char* out, size_t cap) const { mqttProblemText(session_.problem(), out, cap); }
  uint16_t connects() const { return session_.connects(); }
  uint32_t sent() const { return session_.sent(); }
  int32_t lastSentAgeSec() const;
  /** Longest a connection attempt took, in milliseconds (0: none yet). */
  uint16_t openMaxMs() const { return openMaxMs_; }
  void noteOpenMs(uint32_t ms) { if (ms > openMaxMs_) openMaxMs_ = ms > 65535 ? 65535 : uint16_t(ms); }

 private:
  void makeNames(const MqttSettings& m);

  MqttSession session_;
  uint16_t openMaxMs_ = 0;
  bool named_ = false;              // id_ and base_ are made
  uint16_t namesFor_ = 0;           // settings revision they were made for
  char base_[kMqttTopicSize] = "";  // base topic for the current settings
  char id_[kMqttIdSize] = "";       // panel id
};

extern MiniMqtt miniMqtt;
#endif  // USP_MINI_MQTT

}  // namespace uspmini
