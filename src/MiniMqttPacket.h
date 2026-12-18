// MiniMqttPacket.h — the few MQTT 3.1.1 packets the panel sends and reads.
//
// The panel only reports to Home Assistant: it connects, publishes its own
// state (QoS 0), pings the broker and disconnects. It never subscribes, so
// the broker sends it only CONNACK and PINGRESP. Everything here works on
// fixed buffers given by the caller and has no Arduino dependency, so the
// packets are checked on a computer (tests/test_mqtt_packet.cpp).
//
// Packet layout: MQTT Version 3.1.1, OASIS Standard, sections 2 and 3.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace uspmini {

// Packet types (high four bits of the first byte).
constexpr uint8_t kMqttConnect = 0x10;
constexpr uint8_t kMqttConnAck = 0x20;
constexpr uint8_t kMqttPublish = 0x30;
constexpr uint8_t kMqttPingReq = 0xC0;
constexpr uint8_t kMqttPingResp = 0xD0;
constexpr uint8_t kMqttDisconnect = 0xE0;

// Largest packet the panel accepts from the broker. CONNACK and PINGRESP
// are 4 and 2 bytes; anything longer than this means a broken or wrong
// server, and the connection is closed instead of reading on.
constexpr uint32_t kMqttMaxIncoming = 256;

// The two fixed two-byte packets.
constexpr uint8_t kMqttPingPacket[2] = {kMqttPingReq, 0};
constexpr uint8_t kMqttDisconnectPacket[2] = {kMqttDisconnect, 0};

/**
 * Writes the MQTT "remaining length" (1 to 4 bytes) into `out`.
 *
 * @return the number of bytes written, 0 when `value` is too large for
 *         MQTT (over 268 435 455) or `cap` is too small.
 */
inline size_t mqttLength(uint32_t value, uint8_t* out, size_t cap) {
  if (value > 268435455u) return 0;
  size_t n = 0;
  do {
    if (n >= cap) return 0;
    uint8_t digit = value % 128;
    value /= 128;
    if (value) digit |= 0x80;   // more bytes follow
    out[n++] = digit;
  } while (value);
  return n;
}

/**
 * Small helper that appends bytes to a fixed buffer and remembers when
 * something did not fit, so the builders below never write past the end.
 */
class MqttWriter {
 public:
  MqttWriter(uint8_t* out, size_t cap) : out_(out), cap_(cap) {}
  void byte(uint8_t b) {
    if (used_ < cap_) out_[used_++] = b;
    else full_ = true;
  }
  void word(uint16_t v) {
    byte(uint8_t(v >> 8));
    byte(uint8_t(v & 0xFF));
  }
  // A UTF-8 string with its two-byte length in front (MQTT 1.5.3).
  void text(const char* s) {
    const size_t n = s ? strlen(s) : 0;
    if (n > 65535) { full_ = true; return; }
    word(uint16_t(n));
    for (size_t i = 0; i < n; ++i) byte(uint8_t(s[i]));
  }
  // The remaining length of a packet.
  void length(uint32_t value) {
    uint8_t tmp[4];
    const size_t n = mqttLength(value, tmp, sizeof(tmp));
    if (!n) { full_ = true; return; }
    for (size_t i = 0; i < n; ++i) byte(tmp[i]);
  }
  // Bytes written, or 0 when anything did not fit.
  size_t size() const { return full_ ? 0 : used_; }

 private:
  uint8_t* out_;
  size_t cap_;
  size_t used_ = 0;
  bool full_ = false;
};

/** What goes into a CONNECT packet. Empty user or password are left out. */
struct MqttConnectInfo {
  const char* clientId = "";
  const char* user = "";
  const char* pass = "";
  const char* willTopic = "";    // "" = no last will
  const char* willMessage = "";  // sent by the broker if the panel vanishes
  uint16_t keepAliveSec = 60;
};

inline size_t mqttStrLen(const char* s) { return s ? strlen(s) : 0; }

/**
 * Builds a CONNECT packet: clean session, optional last will (QoS 0,
 * retained) and optional user name and password.
 *
 * @return the packet size, or 0 when it does not fit into `cap` bytes.
 */
inline size_t mqttConnectPacket(const MqttConnectInfo& in, uint8_t* out, size_t cap) {
  const bool will = mqttStrLen(in.willTopic) > 0;
  const bool user = mqttStrLen(in.user) > 0;
  const bool pass = user && mqttStrLen(in.pass) > 0;   // MQTT: no password without a user
  // Variable header: protocol name (6), level (1), flags (1), keep alive (2).
  uint32_t body = 10 + 2 + mqttStrLen(in.clientId);
  if (will) body += 2 + mqttStrLen(in.willTopic) + 2 + mqttStrLen(in.willMessage);
  if (user) body += 2 + mqttStrLen(in.user);
  if (pass) body += 2 + mqttStrLen(in.pass);
  uint8_t flags = 0x02;                // clean session
  if (will) flags |= 0x04 | 0x20;      // last will, retained, QoS 0
  if (user) flags |= 0x80;
  if (pass) flags |= 0x40;
  MqttWriter w(out, cap);
  w.byte(kMqttConnect);
  w.length(body);
  w.text("MQTT");
  w.byte(4);                           // protocol level 4 = MQTT 3.1.1
  w.byte(flags);
  w.word(in.keepAliveSec);
  w.text(in.clientId);
  if (will) { w.text(in.willTopic); w.text(in.willMessage); }
  if (user) w.text(in.user);
  if (pass) w.text(in.pass);
  return w.size();
}

/**
 * Room to leave in front of a payload for the PUBLISH header of `topic`:
 * the type byte, up to two length bytes (payloads under 16 KB), the topic
 * length and the topic.
 */
inline size_t mqttPublishRoom(const char* topic) { return 1 + 2 + 2 + mqttStrLen(topic); }

/**
 * Finishes a QoS 0 PUBLISH packet in place, so it goes out as one piece.
 * The payload (`payloadSize` bytes) must already be in `frame`, starting at
 * mqttPublishRoom(topic). The header is written right in front of it.
 *
 * @param start  receives where the packet starts in `frame`
 * @return the packet size from `start`, or 0 for an empty topic or a
 *         payload too long for two length bytes
 */
inline size_t mqttPublishFrame(const char* topic, size_t payloadSize, bool retain,
                               uint8_t* frame, size_t& start) {
  const size_t topicSize = mqttStrLen(topic);
  const uint32_t body = uint32_t(2 + topicSize + payloadSize);
  if (!topicSize || body > 16383) return 0;   // MQTT: a topic is never empty
  uint8_t length[4];
  const size_t lengthSize = mqttLength(body, length, sizeof(length));
  start = mqttPublishRoom(topic) - (1 + lengthSize + 2 + topicSize);
  MqttWriter w(frame + start, 1 + lengthSize + 2 + topicSize);
  w.byte(uint8_t(kMqttPublish | (retain ? 1 : 0)));
  w.length(body);
  w.text(topic);
  return w.size() ? w.size() + payloadSize : 0;
}

/** What the reader found once a whole packet has arrived. */
enum class MqttIn : uint8_t {
  None,      // packet not complete yet
  ConnAck,   // the broker answered CONNECT; see MqttReader::connAckCode()
  PingResp,  // the broker answered a ping
  Other,     // another packet: read and ignored
  Error,     // a packet the panel cannot accept: close the connection
};

/**
 * Reads packets from the broker one byte at a time, so a packet that
 * arrives in pieces is handled across several loop passes. Only the first
 * four bytes of a packet body are kept; the rest is counted and skipped.
 */
class MqttReader {
 public:
  void reset() { *this = MqttReader(); }

  /** Takes one byte. Returns the packet kind once its last byte is in. */
  MqttIn feed(uint8_t b) {
    switch (stage_) {
      case Stage::Type:
        type_ = b;
        length_ = 0;
        shift_ = 0;
        stage_ = Stage::Length;
        return MqttIn::None;
      case Stage::Length:
        return feedLength(b);
      default:
        if (seen_ < sizeof(body_)) body_[seen_] = b;
        ++seen_;
        return seen_ == length_ ? finish() : MqttIn::None;
    }
  }

  /** The return code of the last CONNACK (0 = accepted). */
  uint8_t connAckCode() const { return connAckCode_; }

 private:
  enum class Stage : uint8_t { Type, Length, Body };

  MqttIn feedLength(uint8_t b) {
    length_ |= uint32_t(b & 0x7F) << shift_;
    shift_ += 7;
    if (length_ > kMqttMaxIncoming) return MqttIn::Error;
    if (b & 0x80) return shift_ >= 28 ? MqttIn::Error : MqttIn::None;
    seen_ = 0;
    stage_ = Stage::Body;
    return length_ == 0 ? finish() : MqttIn::None;
  }

  MqttIn finish() {
    stage_ = Stage::Type;
    const uint8_t kind = type_ & 0xF0;
    if (kind == kMqttConnAck) {
      if (length_ != 2 || type_ != kMqttConnAck) return MqttIn::Error;
      connAckCode_ = body_[1];
      return MqttIn::ConnAck;
    }
    if (kind == kMqttPingResp) {
      return length_ == 0 && type_ == kMqttPingResp ? MqttIn::PingResp : MqttIn::Error;
    }
    return MqttIn::Other;
  }

  Stage stage_ = Stage::Type;
  uint8_t type_ = 0;
  uint32_t length_ = 0;
  uint8_t shift_ = 0;
  uint32_t seen_ = 0;
  uint8_t body_[4] = {};
  uint8_t connAckCode_ = 0xFF;
};

}  // namespace uspmini
