// MiniMqttSession.h — the steps of the MQTT report, without any network
// code of its own.
//
//   Off ──(turned on)──> Waiting ──(time and memory allow)──> Connecting
//    ^                      ^                                     │
//    └──(turned off)        └──(failure: wait 5..60 s)── Online <─┘ (CONNACK)
//
// The session is told the time, the memory and whether a step fits before
// the next alert check (MqttInputs), and talks to the broker through a
// MqttPort. On the panel the port is a TCP client (MiniMqtt.cpp); in
// tests/test_mqtt_session.cpp it is a made-up broker, so slow, silent and
// broken brokers are tried on a computer.
//
// Rules that keep alert checks on time:
//   - only opening the connection can wait, at most kMqttOpenMaxMs (the
//     port must give up then); it is done only when `connectFits` says so,
//     and a call that opened the connection only adds the CONNECT packet;
//   - a packet is sent only when `sendFits` says so, as one piece, and the
//     port never waits: it takes the whole packet at once or refuses it.
//     Online, one call sends at most one packet;
//   - reading takes only bytes that have already arrived;
//   - a call that closes the connection does not open a new one;
//   - memory goes to the alert checks first. When an alert check was not
//     sent for lack of memory (MqttInputs::alertsStarved), an open
//     connection is closed at once, and no new one is opened while that
//     lasts. After such a close the report waits 5, 10, 20, 40, then 60
//     minutes (kMqttYieldMs) before it tries again, so a panel without
//     enough memory for both loses at most one alert check per try. The
//     first four waits may end early (mayReturnEarly): the memory was short
//     for a moment only when alert checks succeed again and there is free
//     memory to spare. Each close soon after the one before asks for four
//     times the proof; the waits of 60 minutes always run in full.
//
// Listening (optional): online, the session subscribes to up to two exact
// topics and gives each message that comes there to the port
// (MqttPort::message):
//   - MqttTopicKind::Screen: the topic of the "Home server" screen
//     (MqttInputs::listen), with values and short messages;
//   - MqttTopicKind::Commands: "<base>/set" (MqttInputs::commands), with
//     the few commands Home Assistant may give (MiniMqttCommand.h).
// Each topic has its own SUBSCRIBE packet (packet id 1 and 2), answer and
// counters. Freshness rule: a retained message the broker sends because
// the panel just subscribed is skipped, as it may be hours old. Only
// messages sent while the panel is connected are taken; the sender must
// send them again before their "ttl" runs out, and an old command is
// never carried out.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <memory>
#include <new>
#include "MiniMqttHa.h"
#include "MiniMqttPacket.h"

namespace uspmini {

// Longest the port may take to open the connection (a TCP connect to an
// IPv4 address: no name lookup), and to close it.
constexpr uint32_t kMqttOpenMaxMs = 2000;
constexpr uint32_t kMqttCloseMaxMs = 300;
// Time that must be left before the next alert check to open the
// connection, or to send a packet or close (the waits above plus spare).
constexpr uint32_t kMqttConnectWorstMs = kMqttOpenMaxMs + 1000;
constexpr uint32_t kMqttSendWorstMs = kMqttCloseMaxMs + 200;
// MQTT keep alive: the broker drops the panel after 1.5 x this without a
// packet. The panel pings after kMqttPingEveryMs of silence and gives the
// broker kMqttPingWaitMs to answer.
constexpr uint16_t kMqttKeepAliveSec = 60;
constexpr uint32_t kMqttPingEveryMs = 30000;
constexpr uint32_t kMqttPingWaitMs = 10000;
// A packet that could not go out is built and tried again this often, not
// on every pass of the main loop.
constexpr uint32_t kMqttResendMs = 50;
constexpr uint32_t kMqttConnAckWaitMs = 5000;    // the broker answers CONNECT within this
constexpr uint32_t kMqttSubAckWaitMs = 10000;    // ... and SUBSCRIBE within this
constexpr uint32_t kMqttStateEveryMs = 60000;    // one state message a minute
constexpr uint32_t kMqttRefusedRetryMs = 300000; // wrong password: try again in 5 minutes
constexpr uint32_t kMqttYieldMs = 300000;        // first wait after giving memory to alerts
constexpr uint32_t kMqttYieldMaxMs = 3600000;    // longest such wait: one hour
constexpr uint32_t kMqttYieldResetMs = 1800000;  // online this long: earlier yields are forgotten
// The first wait after giving memory to alerts may end early: not before
// this time, and only after this many good alert checks in a row. Each
// later wait needs four times as much of both: 0.5, 2, 8, 32 minutes and
// 3, 12, 48, 192 checks.
constexpr uint32_t kMqttEarlyMinMs = 30000;
constexpr uint8_t kMqttEarlyGoodChecks = 3;
constexpr uint8_t kMqttEarlyWaits = 4;           // waits that may end early
// Free memory needed to open a connection or build a message, and below
// which an open connection is given up (the caller adds WifiReserve.h).
constexpr uint32_t kMqttConnectHeap = 12000;
constexpr int kMqttReadBatch = 64;               // bytes read from the broker per call
// CONNECT uses only the availability topic. The base capacity includes its NUL.
constexpr size_t kMqttWillSize = kMqttTopicSize + sizeof("/availability") - 1;
// MQTT 3.1.1 variable header and five length-prefixed strings, without NULs.
constexpr size_t kMqttConnectBodyMax = 10 + 5 * 2 +
    (kMqttIdSize - 1) + (kMqttWillSize - 1) + (sizeof("offline") - 1) +
    (kMqttUserSize - 1) + (kMqttPassSize - 1);
static_assert(kMqttConnectBodyMax < 16384, "CONNECT needs a wider Remaining Length");
constexpr size_t kMqttConnectMax = 1 + 2 + kMqttConnectBodyMax;
constexpr size_t kMqttStateMax = 192;            // the state message

/** Where the connection stands (shown in /api/status as "mqtt"). */
enum class MqttLink : uint8_t { Off, Waiting, Connecting, Online };

/** Text of a MqttLink for /api/status. */
inline const char* mqttLinkName(MqttLink link) {
  switch (link) {
    case MqttLink::Waiting: return "waiting";
    case MqttLink::Connecting: return "connecting";
    case MqttLink::Online: return "online";
    default: return "off";
  }
}

/** Where the subscription stands (shown in /api/status as "mqttListen"). */
enum class MqttListen : uint8_t {
  Off,
  Asking,
  On,
  Refused,
  // Commands only: "<base>/set" is also the "Home server" topic. The
  // panel could not tell values from commands there, so it does not
  // take commands (and announces no controls) until one topic changes.
  Clash,
};

/** What became of the last message that came on the listened topic. */
enum class MqttHeard : uint8_t {
  Nothing,    // none came yet
  Taken,      // the port took it
  Refused,    // the port refused it; see MqttSession::refusal()
  TooLarge,   // longer than kMqttMessageMax: skipped
  NoMemory,   // no memory to keep it: skipped
  Retained,   // an old stored message: skipped (freshness rule above)
};

/** The topics the panel listens to; also the index of their state. */
enum class MqttTopicKind : uint8_t { Screen = 0, Commands = 1 };
constexpr uint8_t kMqttTopicKinds = 2;
// Last part of the command topic: "<base>/set".
constexpr const char* kMqttCommandLeaf = "set";

/** What became of a message that was due. */
enum class MqttSent : uint8_t {
  Yes,       // the whole packet went to the network
  Busy,      // the port took nothing: offer the same message again
  NoMemory,  // no memory to build it now: build it again later
  TooLong,   // it can never be built (does not fit its buffer)
};

/** The way to the broker, and the panel values for the messages. */
class MqttPort {
 public:
  virtual ~MqttPort() = default;
  /** Opens the connection to the saved broker; gives up after kMqttOpenMaxMs. */
  virtual bool open() = 0;
  /** Closes the connection; takes at most kMqttCloseMaxMs. */
  virtual void close() = 0;
  virtual bool connected() = 0;
  /** One byte that has already arrived, or -1. Never waits. */
  virtual int read() = 0;
  /**
   * Sends the whole packet at once, or nothing (false: offer it again
   * later). Never waits.
   */
  virtual bool send(const uint8_t* data, size_t size) = 0;
  /** Writes the state message (mqttStateJson); 0 when it does not fit. */
  virtual size_t stateJson(char* out, size_t cap) = 0;
  /** Writes discovery config number `index`; 0 when it does not fit. */
  virtual size_t discoveryJson(size_t index, const char* base, const char* id,
                               char* out, size_t cap) = 0;
  /**
   * Takes a message from the listened topic `kind` (`size` bytes, not
   * ended with a zero byte). Must not wait.
   *
   * @return 0 when it was taken, otherwise a reason of the port's own,
   *         kept for the status (MqttSession::refusal()).
   */
  virtual uint8_t message(MqttTopicKind kind, const char* text, size_t size) = 0;
};

/** What the session is told on every call. Texts must stay valid during it. */
struct MqttInputs {
  uint32_t now = 0;           // milliseconds, wraps like millis()
  uint32_t noise = 0;         // any changing number, spreads the retries
  uint32_t heap = 0;          // free memory, bytes
  uint32_t dropHeap = 0;      // give an open connection up below this
  // Finds the largest free piece of memory, bytes. Slow on the Ultra, so it
  // is asked only when everything else allows an early return.
  uint32_t (*block)() = [] { return uint32_t(0); };
  uint32_t returnHeap = 0;    // free memory needed to end an alert wait early
  uint32_t returnBlock = 0;   // ... and the largest free piece needed for that
  bool wifi = false;          // the panel has its network
  bool connectFits = false;   // kMqttConnectWorstMs are free before the alert check
  bool alertsStarved = false; // the last alert check was not sent for lack of memory
  uint8_t alertsGood = 0;     // good alert checks in a row since that one (AlertSkip::goodSince)
  bool sendFits = false;      // kMqttSendWorstMs are free before the alert check
  bool enabled = false;       // the report is switched on and has a broker address
  bool hostSet = false;
  bool discovery = false;
  uint16_t revision = 0;      // changes when the owner saves other MQTT settings
  const char* user = "";
  const char* pass = "";
  const char* base = "";      // base topic for these settings
  const char* id = "";        // panel id (mqttPanelId)
  // Exact topic of the "Home server" screen, "" for none. A change must
  // come with a new `revision`, so the connection is made again.
  const char* listen = "";
  // Take commands on "<base>/set" (the same rule for a change).
  bool commands = false;
};

/** The MQTT report as a state machine; see the top of this file. */
class MqttSession {
 public:
  /** One step. Does at most one thing that touches the network for long. */
  void service(const MqttInputs& in, MqttPort& port) {
    now_ = in.now;
    if (!started_ || in.revision != revision_) {
      if (!leave(in, port)) return;   // wait for a moment to say goodbye
      started_ = true;
      revision_ = in.revision;
      failures_ = 0;
      retryAt_ = in.now;
      link_ = MqttLink::Off;
      problem_ = MqttProblem::None;
      return;
    }
    if (!in.enabled || !in.hostSet) { switchOff(in, port); return; }
    if (!in.wifi) {
      if (open_) { drop(port); problem_ = MqttProblem::WifiLost; }
      link_ = MqttLink::Waiting;
      return;
    }
    if (!open_) { startConnect(in, port); return; }
    if (in.alertsStarved) { yieldToAlerts(in, port); return; }
    readBroker(in, port);
    if (open_ && link_ == MqttLink::Online) serviceOnline(in, port);
  }

  /** True when the report is off for settings `revision` and nothing is open. */
  bool idle(uint16_t revision) const {
    return started_ && revision_ == revision && !open_ && link_ == MqttLink::Off;
  }
  MqttLink link() const { return link_; }
  MqttProblem problem() const { return problem_; }
  uint16_t connects() const { return connects_; }   // accepted connections since start
  uint32_t sent() const { return sent_; }           // messages sent since start
  /** Seconds since the last message was sent, -1 before the first one. */
  int32_t lastSentAgeSec(uint32_t now) const {
    return sent_ ? int32_t((now - sentAt_) / 1000) : -1;
  }
  // Where the subscription to topic `kind` stands, and its messages.
  MqttListen listen(MqttTopicKind kind = MqttTopicKind::Screen) const {
    return topic(kind).state;
  }
  /** Messages on the topic since start. */
  uint32_t heard(MqttTopicKind kind = MqttTopicKind::Screen) const { return topic(kind).heard; }
  MqttHeard lastHeard(MqttTopicKind kind = MqttTopicKind::Screen) const {
    return topic(kind).last;
  }
  /** The port's reason, for MqttHeard::Refused. */
  uint8_t refusal(MqttTopicKind kind = MqttTopicKind::Screen) const {
    return topic(kind).refusal;
  }
  /** Seconds since the last message came on the topic, -1 before the first. */
  int32_t heardAgeSec(uint32_t now, MqttTopicKind kind = MqttTopicKind::Screen) const {
    const Listened& t = topic(kind);
    return t.heard ? int32_t((now - t.heardAt) / 1000) : -1;
  }

 private:
  /** One listened topic: its subscription and what came there. */
  struct Listened {
    MqttListen state = MqttListen::Off;
    bool due = false;               // SUBSCRIBE still to send on this connection
    MqttHeard last = MqttHeard::Nothing;
    uint8_t refusal = 0;            // port's reason for the last refused message
    uint32_t askedAt = 0;           // time SUBSCRIBE was sent
    uint32_t heard = 0;             // messages since start
    uint32_t heardAt = 0;           // time of the last one
  };
  const Listened& topic(MqttTopicKind kind) const { return topics_[uint8_t(kind)]; }

  // Closes without a word.
  void drop(MqttPort& port) {
    if (open_) port.close();
    open_ = false;
    pingOut_ = blocked_ = false;
    for (Listened& t : topics_) {
      t.due = false;
      t.state = MqttListen::Off;
    }
    reader_.reset();
  }

  // Ends the connection made with the old settings. Online, it first says
  // "offline" on the old topic and goodbye, and for that waits (false)
  // until a packet fits before the alert check.
  bool leave(const MqttInputs& in, MqttPort& port) {
    if (open_ && link_ == MqttLink::Online) {
      if (!in.sendFits) return false;
      if (publishAvailability(port, "offline", true))
        port.send(kMqttDisconnectPacket, sizeof(kMqttDisconnectPacket));
    }
    drop(port);
    return true;
  }

  // The report is switched off (or has no broker address).
  void switchOff(const MqttInputs& in, MqttPort& port) {
    if (!leave(in, port)) return;
    link_ = MqttLink::Off;
    problem_ = in.enabled ? MqttProblem::NoHost : MqttProblem::None;
  }

  // Closes after a problem and plans the next attempt: soon at first, then
  // less often (mqttRetryMs), or after `retryMs` when given.
  void fail(const MqttInputs& in, MqttPort& port, MqttProblem why, uint32_t retryMs = 0) {
    drop(port);
    problem_ = why;
    if (failures_ < 255) ++failures_;
    retryAt_ = in.now + (retryMs ? retryMs : mqttRetryMs(failures_, in.noise));
    link_ = MqttLink::Waiting;
  }

  // An alert check had too little memory while the connection was open:
  // the connection gives its memory back at once and stays closed for a
  // while that grows with every such close in a row (see the top).
  void yieldToAlerts(const MqttInputs& in, MqttPort& port) {
    if (link_ == MqttLink::Online && in.now - onlineAt_ >= kMqttYieldResetMs) yields_ = 0;
    if (yields_ < 255) ++yields_;
    fail(in, port, MqttProblem::AlertMemory, yieldWaitMs());
  }

  // The full wait after close number `yields_` in a row (1 or more).
  uint32_t yieldWaitMs() const {
    if (yields_ > kMqttEarlyWaits) return kMqttYieldMaxMs;
    return kMqttYieldMs << (yields_ - 1);   // 5, 10, 20, 40 minutes
  }

  // True when the wait after giving memory to the alert checks may end
  // before its time. Every close within kMqttYieldResetMs of being online
  // makes the shortest wait and the number of good checks four times as
  // large, so the connection does not open and close again and again.
  bool mayReturnEarly(const MqttInputs& in) const {
    if (problem_ != MqttProblem::AlertMemory || yields_ > kMqttEarlyWaits) return false;
    const uint8_t shift = 2 * (yields_ - 1);   // two bits: times four
    const int32_t left = int32_t(retryAt_ - in.now);
    return left <= int32_t(yieldWaitMs() - (kMqttEarlyMinMs << shift)) &&
           in.alertsGood >= (kMqttEarlyGoodChecks << shift) && in.heap >= in.returnHeap &&
           in.block() >= in.returnBlock;
  }

  // Opens the connection and sends CONNECT, when the wait is over, memory
  // allows it and it fits before the next alert check.
  void startConnect(const MqttInputs& in, MqttPort& port) {
    link_ = MqttLink::Waiting;
    if (in.alertsStarved) return;
    if (int32_t(in.now - retryAt_) < 0 && !mayReturnEarly(in)) return;
    if (in.heap < kMqttConnectHeap) { fail(in, port, MqttProblem::NoMemory); return; }
    if (!in.connectFits) return;
    strncpy(base_, in.base, sizeof(base_) - 1);
    strncpy(id_, in.id, sizeof(id_) - 1);
    open_ = port.open();
    if (!open_) { fail(in, port, MqttProblem::Unreachable); return; }
    char will[kMqttWillSize];
    mqttTopic(base_, "availability", will, sizeof(will));
    MqttConnectInfo info;
    info.clientId = id_;
    info.user = in.user;
    info.pass = in.pass;
    info.willTopic = will;
    info.willMessage = "offline";
    info.keepAliveSec = kMqttKeepAliveSec;
    uint8_t packet[kMqttConnectMax];
    const size_t size = mqttConnectPacket(info, packet, sizeof(packet));
    if (!size || !port.send(packet, size)) { fail(in, port, MqttProblem::SendFailed); return; }
    lastWriteAt_ = stepAt_ = in.now;
    link_ = MqttLink::Connecting;
  }

  // The broker accepted or refused CONNECT.
  void onConnAck(const MqttInputs& in, MqttPort& port) {
    const uint8_t code = reader_.connAckCode();
    if (link_ != MqttLink::Connecting) { fail(in, port, MqttProblem::BadAnswer); return; }
    if (code) {
      fail(in, port, mqttRefusal(code), code == 4 || code == 5 ? kMqttRefusedRetryMs : 0);
      return;
    }
    link_ = MqttLink::Online;
    problem_ = MqttProblem::None;
    ++connects_;
    onlineAt_ = in.now;
    availabilityDue_ = true;
    askFor(MqttTopicKind::Screen, in.listen[0] != 0);
    const bool clash = in.commands && topicsClash(in);
    askFor(MqttTopicKind::Commands, in.commands && !clash);
    if (clash) topics_[uint8_t(MqttTopicKind::Commands)].state = MqttListen::Clash;
    pendingDiscovery_ = 0;
    stateAt_ = in.now - kMqttStateEveryMs;   // send the state right away
  }

  // Reads what the broker sent (never waits) and checks the time limits of
  // the CONNECT answer and of a ping.
  void readBroker(const MqttInputs& in, MqttPort& port) {
    for (int i = 0; i < kMqttReadBatch && open_; ++i) {
      const int b = port.read();
      if (b < 0) break;
      const MqttIn got = reader_.feed(uint8_t(b));
      if (got == MqttIn::Error) fail(in, port, MqttProblem::BadAnswer);
      else if (got == MqttIn::PingResp) pingOut_ = false;
      else if (got == MqttIn::ConnAck) onConnAck(in, port);
      else if (kMqttListenBuilt && got == MqttIn::SubAck) onSubAck(in, port);
      else if (kMqttListenBuilt && got == MqttIn::Publish) onMessage(in, port);
    }
    if (!open_) return;
    if (!port.connected()) fail(in, port, MqttProblem::Lost);
    else if (link_ == MqttLink::Connecting && in.now - stepAt_ >= kMqttConnAckWaitMs)
      fail(in, port, MqttProblem::NoAnswer);
    else if (pingOut_ && in.now - stepAt_ >= kMqttPingWaitMs)
      fail(in, port, MqttProblem::Silent);
    else if (anyWaitsTooLong(in.now))
      fail(in, port, MqttProblem::NoAnswer);   // no SUBACK: connect again later
  }

  // Plans SUBSCRIBE for topic `kind` on a new connection when `wanted`.
  void askFor(MqttTopicKind kind, bool wanted) {
    Listened& t = topics_[uint8_t(kind)];
    t.due = kMqttListenBuilt && wanted;
    t.state = t.due ? MqttListen::Asking : MqttListen::Off;
  }

  // True when the command topic "<base>/set" is the "Home server" topic too.
  bool topicsClash(const MqttInputs& in) const {
    return commandTopicMatches(in.listen, strlen(in.listen));
  }

  // True when SUBSCRIBE for topic `kind` went out and its answer has not
  // come yet.
  bool waitsForSubAck(MqttTopicKind kind) const {
    const Listened& t = topic(kind);
    return kMqttListenBuilt && t.state == MqttListen::Asking && !t.due;
  }
  bool waitsForSubAck() const {
    return waitsForSubAck(MqttTopicKind::Screen) || waitsForSubAck(MqttTopicKind::Commands);
  }
  // True when a SUBSCRIBE has waited longer than kMqttSubAckWaitMs.
  bool anyWaitsTooLong(uint32_t now) const {
    for (uint8_t i = 0; i < kMqttTopicKinds; ++i)
      if (waitsForSubAck(MqttTopicKind(i)) && now - topics_[i].askedAt >= kMqttSubAckWaitMs)
        return true;
    return false;
  }

  // The broker answered SUBSCRIBE. The packet id says which topic: 1 for
  // the screen, 2 for the commands; an answer to another id is not for
  // this panel and is left alone. Code 0 grants the QoS 0 the panel asked
  // for, 0x80 refuses (for example by the broker's access rules). Any
  // other code breaks MQTT: a broker may not grant more than was asked
  // (MQTT 3.1.1, 3.9.3), so the connection is closed.
  void onSubAck(const MqttInputs& in, MqttPort& port) {
    const uint16_t id = reader_.subAckId();
    if (id < kMqttSubscribeId || id >= kMqttSubscribeId + kMqttTopicKinds) return;
    const MqttTopicKind kind = MqttTopicKind(id - kMqttSubscribeId);
    if (!waitsForSubAck(kind)) return;
    const uint8_t code = reader_.subAckCode();
    Listened& t = topics_[uint8_t(kind)];
    if (code == 0) t.state = MqttListen::On;
    else if (code == 0x80) t.state = MqttListen::Refused;
    else fail(in, port, MqttProblem::BadAnswer);
  }

  // Compare the command topic without constructing a temporary string.
  bool commandTopicMatches(const char* name, size_t size) const {
    const size_t baseSize = strlen(base_);
    const size_t leafSize = strlen(kMqttCommandLeaf);
    return size == baseSize + 1 + leafSize && size <= kMqttListenTopicMax &&
        !memcmp(name, base_, baseSize) && name[baseSize] == '/' &&
        !memcmp(name + baseSize + 1, kMqttCommandLeaf, leafSize);
  }

  // True while messages on topic `kind` are taken: once SUBSCRIBE has gone
  // out, while it waits for its answer or is granted. MQTT lets the broker
  // send messages before its SUBACK (3.8.4), but none before SUBSCRIBE and
  // none after a refusal.
  bool listening(MqttTopicKind kind) const {
    return waitsForSubAck(kind) || topic(kind).state == MqttListen::On;
  }

  // Which listened topic `m` came on; false for none. A message whose
  // topic was not kept (no memory, or a topic longer than any the panel
  // listens to) is counted on the screen topic while the panel listens
  // there, else on the command topic.
  bool whichTopic(const MqttInputs& in, const MqttMessage& m, MqttTopicKind& kind) const {
    for (uint8_t i = 0; i < kMqttTopicKinds; ++i) {
      kind = MqttTopicKind(i);
      if (!listening(kind)) continue;
      if (!m.topic) return true;
      if (kind == MqttTopicKind::Commands) {
        if (commandTopicMatches(m.topic, m.topicSize)) return true;
      } else {
        const size_t size = strlen(in.listen);
        if (size && size <= kMqttListenTopicMax && m.topicSize == size &&
            !memcmp(m.topic, in.listen, size)) return true;
      }
    }
    return false;
  }

  // A message came. One on a listened topic is given to the port, unless
  // it cannot be (see MqttHeard); its buffer is freed right after.
  void onMessage(const MqttInputs& in, MqttPort& port) {
    const MqttMessage m = reader_.message();
    MqttTopicKind kind = MqttTopicKind::Screen;
    if (whichTopic(in, m, kind)) {
      Listened& t = topics_[uint8_t(kind)];
      ++t.heard;
      t.heardAt = in.now;
      if (m.noMemory) t.last = MqttHeard::NoMemory;
      else if (m.tooLarge) t.last = MqttHeard::TooLarge;
      else if (m.retained) t.last = MqttHeard::Retained;
      else {
        t.refusal = port.message(kind, m.text, m.textSize);
        t.last = t.refusal ? MqttHeard::Refused : MqttHeard::Taken;
      }
    }
    reader_.dropMessage();
  }

  // Sends SUBSCRIBE for topic `kind` (packet id 1 or 2).
  MqttSent subscribe(const MqttInputs& in, MqttPort& port, MqttTopicKind kind) {
    static_assert(kMqttListenTopicMax + 5 < 128, "SUBSCRIBE needs a wider Remaining Length");
    uint8_t packet[7 + kMqttListenTopicMax];
    char* name = reinterpret_cast<char*>(packet + 6);
    size_t n = 0;
    if (kind == MqttTopicKind::Commands) {
      if (!mqttTopic(base_, kMqttCommandLeaf, name, kMqttListenTopicMax + 1))
        return MqttSent::TooLong;
      n = strlen(name);
    } else {
      n = strlen(in.listen);
      if (!n || n > kMqttListenTopicMax) return MqttSent::TooLong;
      memcpy(name, in.listen, n);
    }
    const uint16_t id = uint16_t(kMqttSubscribeId + uint8_t(kind));
    packet[0] = kMqttSubscribe;
    packet[1] = uint8_t(n + 5);
    packet[2] = uint8_t(id >> 8);
    packet[3] = uint8_t(id);
    packet[4] = uint8_t(n >> 8);
    packet[5] = uint8_t(n);
    packet[6 + n] = 0;
    const size_t size = 7 + n;
    return taken(port.send(packet, size));
  }

  // The first topic whose SUBSCRIBE is still to send; false for none.
  bool subscribeDue(MqttTopicKind& kind) const {
    for (uint8_t i = 0; i < kMqttTopicKinds; ++i) {
      kind = MqttTopicKind(i);
      if (kMqttListenBuilt && topics_[i].due) return true;
    }
    return false;
  }

  // One packet while online: "online", the subscriptions, then the discovery
  // messages one by one, then the state once a minute and a ping when the
  // line was quiet.
  void serviceOnline(const MqttInputs& in, MqttPort& port) {
    if (in.heap < in.dropHeap) { fail(in, port, MqttProblem::NoMemory); return; }
    if (!in.sendFits || resendTooSoon(in.now)) return;
    MqttSent got;
    MqttTopicKind kind = MqttTopicKind::Screen;
    if (availabilityDue_) {
      got = taken(publishAvailability(port, "online", true));
      availabilityDue_ = got != MqttSent::Yes;
    } else if (subscribeDue(kind)) {
      Listened& t = topics_[uint8_t(kind)];
      got = subscribe(in, port, kind);
      t.due = got != MqttSent::Yes;
      t.askedAt = in.now;
    } else if (pendingDiscovery_ < kMqttDiscoveryCount) {
      got = in.heap < kMqttConnectHeap ? MqttSent::NoMemory
                                       : publishDiscovery(in, port, pendingDiscovery_);
      if (got == MqttSent::Yes) ++pendingDiscovery_;
    } else if (in.now - stateAt_ >= kMqttStateEveryMs) {
      got = publishState(port);
      if (got == MqttSent::Yes) {
        stateAt_ = in.now;
        // Only now the connection has proved useful: a broker that accepts
        // but never gets a full report, or never answers SUBSCRIBE, keeps
        // the growing wait.
        if (!waitsForSubAck()) failures_ = 0;
      }
    } else if (!pingOut_ && in.now - lastWriteAt_ >= kMqttPingEveryMs) {
      got = taken(port.send(kMqttPingPacket, sizeof(kMqttPingPacket)));
      pingOut_ = got == MqttSent::Yes;
      if (pingOut_) stepAt_ = in.now;
    } else {
      return;   // nothing is due
    }
    noteSend(in, port, got);
  }

  // True while a packet that could not go out waits for its next try. The
  // try at the end of kMqttPingWaitMs never waits.
  bool resendTooSoon(uint32_t now) const {
    return blocked_ && now - triedAt_ < kMqttResendMs && now - blockedAt_ < kMqttPingWaitMs;
  }

  static MqttSent taken(bool sent) { return sent ? MqttSent::Yes : MqttSent::Busy; }

  // After a message was due. Only a sent one moves the report on. One
  // that was not sent stays due and is tried again kMqttResendMs later (the
  // send buffer or the memory may just be busy for a moment). When that
  // lasts kMqttPingWaitMs, or the message can never be built, the
  // connection is given up: the next one, after the usual growing wait,
  // starts again from "online" and every discovery message.
  void noteSend(const MqttInputs& in, MqttPort& port, MqttSent got) {
    if (got == MqttSent::Yes) {
      blocked_ = false;
      lastWriteAt_ = in.now;
      return;
    }
    triedAt_ = in.now;
    const MqttProblem why =
        got == MqttSent::NoMemory ? MqttProblem::NoMemory : MqttProblem::SendFailed;
    if (got == MqttSent::TooLong) {
      fail(in, port, why);
    } else if (!blocked_) {
      blocked_ = true;
      blockedAt_ = in.now;
    } else if (in.now - blockedAt_ >= kMqttPingWaitMs) {
      fail(in, port, why);
    }
  }

  // Sends the message whose payload (`size` bytes) is already in `frame`
  // behind the room for its header: one packet, one piece.
  MqttSent sendPrepared(MqttPort& port, uint8_t* frame, size_t n, size_t size, bool retain) {
    const size_t body = 2 + n + size;
    const size_t start = body < 128 ? 1 : 0;
    uint8_t* header = frame + start;
    *header++ = uint8_t(kMqttPublish | (retain ? 1 : 0));
    if (body >= 128) *header++ = uint8_t((body & 127) | 128);
    *header++ = uint8_t(body < 128 ? body : body >> 7);
    *header++ = uint8_t(n >> 8);
    *header = uint8_t(n);
    if (!port.send(frame + start, 5 + n + size - start)) return taken(false);
    ++sent_;
    sentAt_ = now_;
    return taken(true);
  }

  // Sends the short availability text under <base>/availability.
  bool publishAvailability(MqttPort& port, const char* payload, bool retain) {
    uint8_t frame[kMqttWillSize + 5 + 8];
    char* name = reinterpret_cast<char*>(frame + 5);
    if (!mqttTopic(base_, "availability", name, kMqttWillSize)) return false;
    const size_t n = strlen(name), size = strlen(payload);
    if (size > 8) return false;
    static_assert(kMqttWillSize + 2 + 8 < 128, "availability length fits one byte");
    memcpy(frame + 5 + n, payload, size);
    return sendPrepared(port, frame, n, size, retain) == MqttSent::Yes;
  }

  // The state message (not retained: an old state is never shown as new).
  MqttSent publishState(MqttPort& port) {
    const size_t n = strlen(base_) + sizeof("/state") - 1;
    const size_t room = 5 + n;
    std::unique_ptr<uint8_t[]> frame(new (std::nothrow) uint8_t[room + kMqttStateMax]);
    if (!frame) return MqttSent::NoMemory;
    char* name = reinterpret_cast<char*>(frame.get() + 5);
    if (!mqttTopic(base_, "state", name, n + 1)) return MqttSent::TooLong;
    const size_t size = port.stateJson(reinterpret_cast<char*>(frame.get() + room), kMqttStateMax);
    if (!size || size >= kMqttStateMax) return MqttSent::TooLong;
    return sendPrepared(port, frame.get(), n, size, false);
  }

  // Discovery message number `index`: its config, or, with discovery off
  // (and for a control, with commands off or clashing), an empty retained message that
  // removes a config announced earlier.
  MqttSent publishDiscovery(const MqttInputs& in, MqttPort& port, uint8_t index) {
    const bool controls =
        in.commands && topic(MqttTopicKind::Commands).state != MqttListen::Clash;
    const bool announce = in.discovery && (!mqttIsControl(index) || controls);
    const size_t cap = announce ? kMqttPayloadMax : 1;
    std::unique_ptr<uint8_t[]> frame(new (std::nothrow) uint8_t[5 + kMqttTopicMax + cap]);
    if (!frame) return MqttSent::NoMemory;
    char* name = reinterpret_cast<char*>(frame.get() + 5);
    if (!mqttDiscoveryTopic(id_, index, name, kMqttTopicMax)) return MqttSent::TooLong;
    const size_t n = strlen(name), room = 5 + n;
    size_t size = 0;
    if (announce) {
      size = port.discoveryJson(index, base_, id_, reinterpret_cast<char*>(frame.get() + room), cap);
      if (!size || size >= cap) return MqttSent::TooLong;
    }
    return sendPrepared(port, frame.get(), n, size, true);
  }

  MqttReader reader_;
  MqttLink link_ = MqttLink::Off;
  MqttProblem problem_ = MqttProblem::None;
  bool started_ = false;
  bool open_ = false;             // the port holds a connection
  bool availabilityDue_ = false;
  bool pingOut_ = false;          // a ping waits for its answer
  bool blocked_ = false;          // the port refused the last packet
  Listened topics_[kMqttTopicKinds];   // the screen topic and the command topic
  uint8_t failures_ = 0;          // failed attempts in a row
  uint8_t yields_ = 0;            // closes for the alert checks in a row
  uint32_t onlineAt_ = 0;         // time the broker accepted the connection
  uint8_t pendingDiscovery_ = 0;  // next discovery message to send
  uint16_t revision_ = 0;         // settings revision the connection was made for
  uint16_t connects_ = 0;
  uint32_t retryAt_ = 0;          // time of the next connection attempt
  uint32_t stepAt_ = 0;           // time of the CONNECT or the last ping
  uint32_t lastWriteAt_ = 0;
  uint32_t stateAt_ = 0;          // time of the last state message
  uint32_t sentAt_ = 0;           // time of the last message (pings do not count)
  uint32_t now_ = 0;              // time of the current call
  uint32_t blockedAt_ = 0;        // time of the first refused packet
  uint32_t triedAt_ = 0;          // time of the last try to send it
  uint32_t sent_ = 0;
  char base_[kMqttTopicSize] = "";
  char id_[kMqttIdSize] = "";
};

}  // namespace uspmini
