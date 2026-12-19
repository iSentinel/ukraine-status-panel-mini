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
// With a topic set for the "Home server" screen ("widgetTopic"), the panel
// also subscribes to that one topic and shows the values sent there on that
// screen, exactly as if they came over /api/widgets (MiniWidget.h). A text
// with the key "notice" on that topic is a short message for the whole
// screen instead (MiniNotice.h). Old retained messages are not shown
// (freshness rule: MiniMqttSession.h).
//
// With "commands" on (off by default), the panel also listens to
// "<base>/set" for a few commands from a fixed list: brightness, which
// screen to show and a short message (MiniMqttCommand.h). Never a restart,
// an update or a settings change.
//
// Alerts always come first: the connection is opened and a packet is sent
// only when that surely ends before the next alert check, the same rule as
// for the Shelly and SvitloBot requests. An alert also covers the "Home
// server" screen like any other.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "config.h"
#include "MiniMqttSession.h"
#if USP_MINI_MQTT_WIDGETS
#include "MiniNotice.h"
#endif

struct Settings;
struct MqttSettings;

namespace uspmini {

#if USP_MINI_MQTT
// Reason of a message refused because the "Home server" screen is off;
// other reasons are the WidgetError, NoticeError and MqttCommandError
// values (MqttSession::refusal()).
constexpr uint8_t kMqttScreenOff = 255;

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
  // A listened topic ("Home server" screen or commands): subscription,
  // messages and the last result.
  MqttListen listen(MqttTopicKind kind = MqttTopicKind::Screen) const {
    return session_.listen(kind);
  }
  uint32_t heard(MqttTopicKind kind = MqttTopicKind::Screen) const { return session_.heard(kind); }
  MqttHeard lastHeard(MqttTopicKind kind = MqttTopicKind::Screen) const {
    return session_.lastHeard(kind);
  }
  uint8_t refusal(MqttTopicKind kind = MqttTopicKind::Screen) const {
    return session_.refusal(kind);
  }
  int32_t heardAgeSec(MqttTopicKind kind = MqttTopicKind::Screen) const;
  /** Longest a connection attempt took, in milliseconds (0: none yet). */
  uint16_t openMaxMs() const { return openMaxMs_; }
  void noteOpenMs(uint32_t ms) { if (ms > openMaxMs_) openMaxMs_ = ms > 65535 ? 65535 : uint16_t(ms); }
#if USP_MINI_MQTT_WIDGETS
  /** Duplicate and rate limit of the messages for the whole screen. */
  NoticeGate& notices() { return notices_; }
#endif

 private:
  void makeNames(const MqttSettings& m);

  MqttSession session_;
  uint16_t openMaxMs_ = 0;
#if USP_MINI_MQTT_WIDGETS
  NoticeGate notices_;
#endif
  bool named_ = false;              // id_ and base_ are made
  uint16_t namesFor_ = 0;           // settings revision they were made for
  char base_[kMqttTopicSize] = "";  // base topic for the current settings
  char id_[kMqttIdSize] = "";       // panel id
};

extern MiniMqtt miniMqtt;
#endif  // USP_MINI_MQTT

}  // namespace uspmini
