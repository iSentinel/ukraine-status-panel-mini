// MiniMqttPacket.h — the few MQTT 3.1.1 packets the panel sends and reads.
//
// The panel connects, publishes its own state (QoS 0), pings the broker and
// disconnects. When the owner sets a topic for the "Home server" screen, it
// also subscribes to that one exact topic (QoS 0) and reads the messages
// the broker sends there. Everything here works on fixed buffers given by
// the caller, or on one buffer of known size for an incoming message, and
// has no Arduino dependency, so the packets are checked on a computer
// (tests/test_mqtt_packet.cpp).
//
// QoS rule: the panel asks for QoS 0 only ("at most once"). The broker must
// then send every message with QoS 0 (MQTT 3.1.1, 3.8.4), so the panel
// never has to answer a message. A message with QoS 1 or 2 breaks that
// rule, and the connection is closed.
//
// Packet layout: MQTT Version 3.1.1, OASIS Standard, sections 2 and 3.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <memory>
#include <new>

// 1: the panel can also take the values of the "Home server" screen
// (MiniWidget.h) from one MQTT topic, "widgetTopic" (empty = off).
// -D USP_MINI_MQTT_WIDGETS=0: a build without it: no "widgetTopic" setting,
// no subscription, and the web page leaves out its field. Every build
// with -D USP_MINI_MQTT=0 or -D USP_MINI_WIDGETS=0 sets this to 0 too.
#ifndef USP_MINI_MQTT_WIDGETS
#define USP_MINI_MQTT_WIDGETS 1
#endif

namespace uspmini {

// True when this build can listen to a topic. With 0 the compiler leaves
// out the code that reads SUBACK and messages, so a build without the
// "Home server" topic does not pay for it in flash.
constexpr bool kMqttListenBuilt = USP_MINI_MQTT_WIDGETS != 0;

// Packet types (high four bits of the first byte).
constexpr uint8_t kMqttConnect = 0x10;
constexpr uint8_t kMqttConnAck = 0x20;
constexpr uint8_t kMqttPublish = 0x30;
constexpr uint8_t kMqttSubscribe = 0x82;   // type 8 with the flags MQTT asks for
constexpr uint8_t kMqttSubAck = 0x90;
constexpr uint8_t kMqttPingReq = 0xC0;
constexpr uint8_t kMqttPingResp = 0xD0;
constexpr uint8_t kMqttDisconnect = 0xE0;

// Largest packet the panel accepts from the broker, except PUBLISH.
// CONNACK, SUBACK and PINGRESP are 4, 5 and 2 bytes; anything longer than
// this means a broken or wrong server, and the connection is closed
// instead of reading on.
constexpr uint32_t kMqttMaxIncoming = 256;
// Incoming messages (PUBLISH). The panel keeps at most kMqttMessageMax
// bytes of one: the topic length (2), the longest topic the panel
// subscribes to (52: a base topic of 48 and "/set", the command topic of
// MiniMqttSession.h) and the longest text the "Home server" screen takes
// (512, kWidgetMaxBytes in MiniWidget.h). A longer message, up to
// kMqttSkipMax, is still read to its end, so the connection stays usable,
// but it is not kept: the bytes past this limit are counted and skipped.
// A message longer than kMqttSkipMax means a wrong sender or a broken
// line, and the connection is closed.
constexpr size_t kMqttListenTopicMax = 52;
constexpr size_t kMqttListenTextMax = 512;
constexpr uint32_t kMqttMessageMax = 2 + kMqttListenTopicMax + kMqttListenTextMax;
constexpr uint32_t kMqttSkipMax = 16384;
// Packet id of the first SUBSCRIBE the panel sends per connection (the
// "Home server" topic); the command topic has the next one.
constexpr uint16_t kMqttSubscribeId = 1;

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
  if (!topicSize || topicSize > 16381 || payloadSize > 16381 - topicSize) return 0;
  const size_t body = 2 + topicSize + payloadSize;
  start = body < 128 ? 1 : 0;
  uint8_t* header = frame + start;
  *header++ = uint8_t(kMqttPublish | (retain ? 1 : 0));
  if (body >= 128) *header++ = uint8_t((body & 127) | 128);
  *header++ = uint8_t(body < 128 ? body : body >> 7);
  *header++ = uint8_t(topicSize >> 8);
  *header++ = uint8_t(topicSize);
  memcpy(header, topic, topicSize);
  return 5 + topicSize + payloadSize - start;
}

/**
 * Builds a SUBSCRIBE packet for one exact topic with QoS 0.
 *
 * @return the packet size, or 0 for an empty topic or when it does not
 *         fit into `cap` bytes.
 */
inline size_t mqttSubscribePacket(const char* topic, uint16_t id, uint8_t* out, size_t cap) {
  const size_t topicSize = mqttStrLen(topic);
  if (!topicSize) return 0;   // MQTT: a topic is never empty
  MqttWriter w(out, cap);
  w.byte(kMqttSubscribe);
  w.length(uint32_t(2 + 2 + topicSize + 1));   // packet id, topic, QoS byte
  w.word(id);
  w.text(topic);
  w.byte(0);                                   // QoS 0
  return w.size();
}

/** What the reader found once a whole packet has arrived. */
enum class MqttIn : uint8_t {
  None,      // packet not complete yet
  ConnAck,   // the broker answered CONNECT; see MqttReader::connAckCode()
  PingResp,  // the broker answered a ping
  SubAck,    // the broker answered SUBSCRIBE; see MqttReader::subAckCode()
  Publish,   // a message came; see MqttReader::message()
  Other,     // another packet: read and ignored
  Error,     // a packet the panel cannot accept: close the connection
};

/**
 * A message from the broker, as MqttReader::message() gives it. The texts
 * are not ended with a zero byte: use the sizes. They stay valid until the
 * next byte is fed or MqttReader::dropMessage() is called.
 */
struct MqttMessage {
  const char* topic = nullptr;     // nullptr when it was not kept
  size_t topicSize = 0;
  const char* text = nullptr;      // the payload; nullptr when it was not kept
  size_t textSize = 0;
  bool retained = false;   // a stored message, sent because the panel just subscribed
  bool tooLarge = false;   // longer than kMqttMessageMax: not kept
  bool noMemory = false;   // there was no memory to keep it
};

/**
 * Reads packets from the broker one byte at a time, so a packet that
 * arrives in pieces is handled across several loop passes. Of most
 * packets only the first four bytes of the body are kept; the rest is
 * counted and skipped. A message (PUBLISH) is kept in a buffer of its own
 * size, at most kMqttMessageMax bytes, taken when its length is known.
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
        keep(b);
        ++seen_;
        return seen_ == length_ ? finish() : MqttIn::None;
    }
  }

  /** The return code of the last CONNACK (0 = accepted). */
  uint8_t connAckCode() const { return connAckCode_; }
  /** Packet id and return code of the last SUBACK (0x80 = refused). */
  uint16_t subAckId() const { return subAckId_; }
  uint8_t subAckCode() const { return subAckCode_; }
  /**
   * The last message, right after feed() gave MqttIn::Publish (before the
   * next byte is fed). It is worked out from the kept bytes each time, so
   * the reader keeps no copy of it in memory between messages.
   */
  MqttMessage message() const {
    MqttMessage m;
    m.retained = type_ & 0x01;
    m.noMemory = !kept_;
    m.tooLarge = length_ > keptSize_;
    if (m.noMemory) return m;
    const size_t topicSize = size_t(kept_[0] << 8 | kept_[1]);   // checked by finishMessage()
    // The topic of a message that is too large is still known when it was
    // kept, so the panel can tell which of its topics the message came on.
    if (2 + topicSize > keptSize_) return m;
    m.topicSize = topicSize;
    m.topic = reinterpret_cast<const char*>(kept_.get()) + 2;
    if (m.tooLarge) return m;
    m.text = m.topic + m.topicSize;
    m.textSize = length_ - 2 - m.topicSize;
    return m;
  }
  /** Frees the buffer of the last message once it is handled. */
  void dropMessage() { kept_.reset(); }

 private:
  enum class Stage : uint8_t { Type, Length, Body };

  bool isPublish() const { return (type_ & 0xF0) == kMqttPublish; }

  MqttIn feedLength(uint8_t b) {
    if (shift_ >= 28) return MqttIn::Error;   // MQTT: at most four length bytes
    length_ |= uint32_t(b & 0x7F) << shift_;
    shift_ += 7;
    // A message may be longer: it is skipped past kMqttMessageMax.
    const bool message = kMqttListenBuilt && isPublish();
    if (length_ > (message ? kMqttSkipMax : kMqttMaxIncoming)) return MqttIn::Error;
    if (b & 0x80) return shift_ >= 28 ? MqttIn::Error : MqttIn::None;
    seen_ = 0;
    stage_ = Stage::Body;
    if (message) startMessage();
    return length_ == 0 ? finish() : MqttIn::None;
  }

  // Takes the buffer for a message whose length is now known.
  void startMessage() {
    dropMessage();
    keptSize_ = length_ < kMqttMessageMax ? length_ : kMqttMessageMax;
    if (keptSize_) kept_.reset(new (std::nothrow) uint8_t[keptSize_]);
  }

  // Keeps one byte of the body where there is room for it.
  void keep(uint8_t b) {
    if (seen_ < sizeof(body_)) body_[seen_] = b;
    if (kept_ && seen_ < keptSize_) kept_[seen_] = b;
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
    if (!kMqttListenBuilt) return MqttIn::Other;
    if (kind == kMqttSubAck) {
      if (length_ != 3 || type_ != kMqttSubAck) return MqttIn::Error;
      subAckId_ = uint16_t(body_[0] << 8 | body_[1]);
      subAckCode_ = body_[2];
      return MqttIn::SubAck;
    }
    return kind == kMqttPublish ? finishMessage() : MqttIn::Other;
  }

  // A whole message is in: checks its frame (message() then reads it).
  MqttIn finishMessage() {
    if (type_ & 0x06) return MqttIn::Error;   // QoS 1 or 2: see the QoS rule above
    const uint32_t topicSize = length_ >= 2 ? uint32_t(body_[0] << 8 | body_[1]) : 0;
    if (!topicSize || 2 + topicSize > length_) return MqttIn::Error;
    return MqttIn::Publish;
  }

  Stage stage_ = Stage::Type;
  uint8_t type_ = 0;
  uint32_t length_ = 0;
  uint8_t shift_ = 0;
  uint32_t seen_ = 0;
  uint8_t body_[4] = {};
  uint8_t connAckCode_ = 0xFF;
  uint8_t subAckCode_ = 0xFF;
  uint16_t subAckId_ = 0;
  std::unique_ptr<uint8_t[]> kept_;   // the message being read, or nullptr
  uint32_t keptSize_ = 0;             // its size, at most kMqttMessageMax
};

}  // namespace uspmini
