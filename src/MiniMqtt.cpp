// MiniMqtt.cpp — the MQTT / Home Assistant report (see MiniMqtt.h).
//
// The report is a small state machine driven by the main loop:
//
//   Off ──(turned on)──> Waiting ──(time and memory allow)──> Connecting
//    ^                      ^                                     │
//    └──(turned off)        └──(failure: wait 5..60 s)── Online <─┘ (CONNACK)
//
// Each call does at most one thing that may wait on the network, and only
// when it ends before the next alert check (MiniClient::lanStepFits).
#include "MiniMqtt.h"

namespace uspmini {
const char* mqttLinkName(MqttLink link) {
  switch (link) {
    case MqttLink::Waiting: return "waiting";
    case MqttLink::Connecting: return "connecting";
    case MqttLink::Online: return "online";
    default: return "off";
  }
}
}  // namespace uspmini

#if USP_MINI_MQTT
#include <Arduino.h>
#include <memory>
#include <new>
#include "BuildInfo.h"
#include "MiniClient.h"
#include "MiniMqttPacket.h"
#include "Net.h"
#include "Platform.h"
#include "Settings.h"
#include "WifiReserve.h"

namespace uspmini {
namespace {
// Network waits. A connection (name lookup, TCP connect and CONNECT) takes
// at most two kIoTimeoutMs waits, a message one; the "worst" values add
// spare time and are what must be left before the next alert check.
constexpr uint16_t kIoTimeoutMs = 2000;
constexpr uint32_t kConnectWorstMs = 8000;
constexpr uint32_t kWriteWorstMs = 3000;
// MQTT keep alive: the broker drops the panel after 1.5 x this without a
// packet. The panel pings after kPingEveryMs of silence and gives the
// broker kPingWaitMs to answer.
constexpr uint16_t kKeepAliveSec = 60;
constexpr uint32_t kPingEveryMs = 30000;
constexpr uint32_t kPingWaitMs = 10000;
constexpr uint32_t kConnAckWaitMs = 5000;   // the broker answers CONNECT within this
constexpr uint32_t kStateEveryMs = 60000;   // one state message a minute
constexpr uint32_t kRefusedRetryMs = 300000;   // wrong password: try again in 5 minutes
// Free memory needed to open a connection or build a discovery message,
// and below which an open connection is given up (WifiReserve.h).
constexpr uint32_t kConnectHeap = 12000;
constexpr uint32_t kDropHeap = WifiReserveFreeHeap + 2048;
constexpr int kReadBatch = 64;   // bytes read from the broker per loop pass
constexpr size_t kConnectMax = 256;   // CONNECT packet with the longest settings
}  // namespace

/** The TCP connection and the reader of the broker's packets. */
struct MiniMqtt::Connection {
  NetClient client;
  MqttReader reader;
};

MiniMqtt miniMqtt;

int32_t MiniMqtt::lastSentAgeSec() const {
  return sent_ ? int32_t((millis() - sentAt_) / 1000) : -1;
}

void MiniMqtt::service(const Settings& settings) {
  const uint32_t now = millis();
  const MqttSettings& m = settings.mqtt;
  followSettings(settings);
  if (!m.enabled || !m.host[0]) {
    if (conn_) close("", true);
    link_ = MqttLink::Off;
    error_ = m.enabled ? "no broker address" : "";
    return;
  }
  if (!netConnected()) {
    if (conn_) close("Wi-Fi connection lost", false);
    link_ = MqttLink::Waiting;
    return;
  }
  if (!conn_) {
    startConnect(settings, now);
    return;
  }
  readBroker(now);
  if (conn_ && link_ == MqttLink::Online) serviceOnline(settings, now);
}

// After the owner saved other MQTT settings: the connection made with the
// old ones is ended ("offline" goes to the old topic) and a new one is
// opened at once.
void MiniMqtt::followSettings(const Settings& settings) {
  if (settings.mqtt.revision == revision_) return;
  close("", true);
  revision_ = settings.mqtt.revision;
  failures_ = 0;
  retryAt_ = millis();
  link_ = MqttLink::Off;
}

// Ends the connection. `polite`: first say "offline" and goodbye, if the
// broker is online and there is time before the next alert check.
void MiniMqtt::close(const char* why, bool polite) {
  if (conn_) {
    if (polite && link_ == MqttLink::Online && miniClient.lanStepFits(kWriteWorstMs)) {
      publishLeaf("availability", "offline", true);
      sendPacket(kMqttDisconnectPacket, sizeof(kMqttDisconnectPacket));
    }
    conn_->client.stop();
    delete conn_;
    conn_ = nullptr;
  }
  pingOut_ = false;
  if (why) error_ = why;
}

// Closes the connection after a problem and plans the next attempt:
// soon at first, then less often (mqttRetryMs), or in 5 minutes when the
// broker refused the user name or password.
void MiniMqtt::fail(const char* why, uint32_t retryMs) {
  close(why, false);
  if (failures_ < 255) ++failures_;
  if (!retryMs) retryMs = mqttRetryMs(failures_, platformRandom());
  retryAt_ = millis() + retryMs;
  link_ = MqttLink::Waiting;
}

// The panel id and the base topic for these settings.
void MiniMqtt::makeNames(const Settings& settings) {
  uint8_t mac[6] = {};
  platformReadStationMac(mac);
  mqttPanelId(mac, FW_HOST_MODEL, id_);
  if (settings.mqtt.topic[0]) strlcpy(base_, settings.mqtt.topic, sizeof(base_));
  else mqttDefaultBase(mac, FW_HOST_MODEL, base_);
}

// Opens the connection and sends CONNECT, when the wait is over, memory
// allows it and it fits before the next alert check.
void MiniMqtt::startConnect(const Settings& settings, uint32_t now) {
  if (link_ == MqttLink::Off) link_ = MqttLink::Waiting;
  if (int32_t(now - retryAt_) < 0) return;
  if (ESP.getFreeHeap() < kConnectHeap) { fail("not enough memory", 0); return; }
  if (!miniClient.lanStepFits(kConnectWorstMs)) return;
  conn_ = new (std::nothrow) Connection();
  if (!conn_) { fail("not enough memory", 0); return; }
  conn_->client.setTimeout(kIoTimeoutMs);
#if defined(ARDUINO_ARCH_ESP32)
  const bool open = conn_->client.connect(settings.mqtt.host, settings.mqtt.port, kIoTimeoutMs);
#else
  const bool open = conn_->client.connect(settings.mqtt.host, settings.mqtt.port);
#endif
  if (!open) { fail("broker not reachable", 0); return; }
  conn_->client.setNoDelay(true);
  makeNames(settings);
  char will[kMqttTopicMax];
  mqttTopic(base_, "availability", will, sizeof(will));
  MqttConnectInfo info;
  info.clientId = id_;
  info.user = settings.mqtt.user;
  info.pass = settings.mqtt.pass;
  info.willTopic = will;
  info.willMessage = "offline";
  info.keepAliveSec = kKeepAliveSec;
  uint8_t packet[kConnectMax];
  const size_t size = mqttConnectPacket(info, packet, sizeof(packet));
  if (!size || !sendPacket(packet, size)) { fail("could not send to broker", 0); return; }
  link_ = MqttLink::Connecting;
  stepAt_ = now;
}

// Reads what the broker sent (never waits) and checks the time limits of
// the CONNECT answer and of a ping.
void MiniMqtt::readBroker(uint32_t now) {
  NetClient& c = conn_->client;
  for (int i = 0; i < kReadBatch && c.available() > 0; ++i) {
    const int b = c.read();
    if (b < 0) break;
    const MqttIn got = conn_->reader.feed(uint8_t(b));
    if (got == MqttIn::Error || (got == MqttIn::ConnAck && link_ != MqttLink::Connecting)) {
      fail("unexpected answer from broker", 0);
      return;
    }
    if (got == MqttIn::PingResp) pingOut_ = false;
    if (got != MqttIn::ConnAck) continue;
    const uint8_t code = conn_->reader.connAckCode();
    if (code) { fail(mqttConnAckText(code), code == 4 || code == 5 ? kRefusedRetryMs : 0); return; }
    link_ = MqttLink::Online;
    failures_ = 0;
    error_ = "";
    ++connects_;
    availabilityDue_ = true;
    pendingDiscovery_ = 0;
    stateAt_ = now - kStateEveryMs;   // send the state right away
  }
  if (!c.connected()) fail("connection lost", 0);
  else if (link_ == MqttLink::Connecting && now - stepAt_ >= kConnAckWaitMs) fail("no answer from broker", 0);
  else if (pingOut_ && now - stepAt_ >= kPingWaitMs) fail("broker stopped answering", 0);
}

// One message while online: "online", then the discovery messages one by
// one, then the state once a minute and a ping when the line was quiet.
void MiniMqtt::serviceOnline(const Settings& settings, uint32_t now) {
  if (ESP.getFreeHeap() < kDropHeap) { fail("not enough memory", 0); return; }
  if (!miniClient.lanStepFits(kWriteWorstMs)) return;
  bool ok = true;
  if (availabilityDue_) {
    ok = publishLeaf("availability", "online", true);
    availabilityDue_ = !ok;
  } else if (pendingDiscovery_ < kMqttSensorCount) {
    if (ESP.getFreeHeap() < kConnectHeap) return;   // try again on a later pass
    ok = publishDiscovery(settings, pendingDiscovery_);
    if (ok) ++pendingDiscovery_;
  } else if (now - stateAt_ >= kStateEveryMs) {
    ok = publishState();
    if (ok) stateAt_ = now;
  } else if (!pingOut_ && now - lastWriteAt_ >= kPingEveryMs) {
    ok = sendPacket(kMqttPingPacket, sizeof(kMqttPingPacket));
    pingOut_ = ok;
    stepAt_ = now;
  }
  if (!ok) fail("could not send to broker", 0);
}

// Sends raw bytes; false when not all of them went out in time.
bool MiniMqtt::sendPacket(const uint8_t* data, size_t size) {
  if (!conn_ || conn_->client.write(data, size) != size) return false;
  lastWriteAt_ = millis();
  return true;
}

// Sends one QoS 0 message: the header with the topic, then the payload.
bool MiniMqtt::publish(const char* topic, const char* payload, size_t size, bool retain) {
  uint8_t head[kMqttTopicMax + 8];
  const size_t n = mqttPublishHeader(topic, size, retain, head, sizeof(head));
  if (!n || !sendPacket(head, n)) return false;
  if (size && !sendPacket(reinterpret_cast<const uint8_t*>(payload), size)) return false;
  ++sent_;
  sentAt_ = millis();
  return true;
}

// Sends `payload` under <base>/<leaf>.
bool MiniMqtt::publishLeaf(const char* leaf, const char* payload, bool retain) {
  char topic[kMqttTopicMax];
  return mqttTopic(base_, leaf, topic, sizeof(topic)) &&
         publish(topic, payload, strlen(payload), retain);
}

// The state message (not retained: an old state is never shown as new).
bool MiniMqtt::publishState() {
  MqttState st;
  st.alert = miniClient.alertsEnabled() ? alertName(miniClient.alert()) : "off";
  st.rssi = netRSSI();
  st.heap = ESP.getFreeHeap();
  st.uptime = millis() / 1000;
  st.alertLateMs = miniClient.alertLateMaxMs();
  st.version = FW_VERSION_FULL;
  char json[192];
  const size_t size = mqttStateJson(st, json, sizeof(json));
  return size && publishLeaf("state", json, false);
}

// Discovery message number `index`: its config, or, with discovery off, an
// empty retained message that removes a config announced earlier.
bool MiniMqtt::publishDiscovery(const Settings& settings, uint8_t index) {
  const MqttSensor& sensor = kMqttSensors[index];
  char topic[kMqttTopicMax];
  if (!mqttDiscoveryTopic(id_, sensor, topic, sizeof(topic))) return false;
  if (!settings.mqtt.discovery) return publish(topic, "", 0, true);
  std::unique_ptr<char[]> json(new (std::nothrow) char[kMqttPayloadMax]);
  if (!json) return true;   // no memory now: skip this one, the rest still go out
  char url[24];
  snprintf(url, sizeof(url), "http://%s/", netIP().c_str());
  const MqttDevice device{id_, netHostname(), FW_VARIANT, FW_VERSION_FULL, url};
  const size_t size = mqttDiscoveryJson(sensor, device, base_, json.get(), kMqttPayloadMax);
  return size && publish(topic, json.get(), size, true);
}

}  // namespace uspmini
#endif  // USP_MINI_MQTT
