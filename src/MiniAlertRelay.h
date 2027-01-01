// MiniAlertRelay.h — the owner's own alert server ("alert relay") as an
// additional source of alerts. Off by default.
//
// The relay (tools/alert_relay) runs in the home network, asks the alert
// services and tells the panel about an alert at once, over one plain TCP
// connection that stays open. The panel keeps asking its own sources
// (Kyiv Digital, siren.pp.ua, NEPTUN) exactly as without a relay:
//   - an alert of either source is shown;
//   - an all-clear needs both, as long as both answer (AlertBlend);
//   - without the relay everything works as before.
//
// Plain TCP can be changed on its way, so every message is signed with a
// key that only the relay and the panel know, and carries the time it was
// sent. An old message sent again is refused. tools/alert_relay/protocol.py
// describes the bytes.
//
// Only plain C++ here, so the host test can check it
// (tests/test_alert_relay.cpp). The TCP part is in MiniAlertRelay.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "MiniAlertState.h"
#include "MiniRegionalState.h"

#ifndef USP_MINI_ALERT_RELAY
#define USP_MINI_ALERT_RELAY 0
#endif

namespace uspmini {

constexpr uint16_t kRelayPort = 8642;
constexpr size_t kRelayKeyLen = 32;      // letters and digits
constexpr size_t kRelayHeadLen = 8;      // the request without the district
constexpr size_t kRelayRequestMax = kRelayHeadLen + kDistrictKeySize - 1;
constexpr size_t kRelayBodyLen = 16;     // the signed part of a frame
constexpr size_t kRelayTagLen = 16;      // the signature
constexpr size_t kRelayFrameLen = kRelayBodyLen + kRelayTagLen;
constexpr uint8_t kRelayVersion = 1;
// The clocks of the relay and the panel may differ by this much.
constexpr uint32_t kRelayClockSec = 15;

/** Why the relay is not used right now. */
// The page gets them as words: relayProblemText() in WebPortal.cpp, same order.
enum class RelayProblem : uint8_t {
  None, Setup, Connect, Closed, Silent, Signature, Clock, NoData, Memory
};
enum class RelayLink : uint8_t { Off, Waiting, Online };

/** True for a key the relay can print: 32 letters and digits. */
inline bool relayValidKey(const char* key) {
  if (!key || strlen(key) != kRelayKeyLen) return false;
  for (const char* c = key; *c; ++c)
    if (!((*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z')))
      return false;
  return true;
}

/** What the panel asks the relay for: one place. */
struct RelayRequest {
  uint8_t bytes[kRelayRequestMax] = {};
  uint8_t size = 0;

  RelayRequest() = default;
  RelayRequest(uint16_t region, const char* district) {
    const size_t name = strnlen(district, kDistrictKeySize - 1);
    const uint8_t head[kRelayHeadLen] = {'U', 'S', 'P', 'H', kRelayVersion, uint8_t(name),
                                         uint8_t(region >> 8), uint8_t(region)};
    memcpy(bytes, head, kRelayHeadLen);
    memcpy(bytes + kRelayHeadLen, district, name);
    size = uint8_t(kRelayHeadLen + name);
  }
  bool same(const RelayRequest& other) const {
    return size == other.size && !memcmp(bytes, other.bytes, size);
  }
};

/** The connection, made by MiniAlertRelay.cpp (or by the host test). */
class RelayPort {
 public:
  /** Connect and send the request. May wait for a short, limited time. */
  virtual bool open(const RelayRequest& request) = 0;
  /** Take at most `capacity` bytes that are there already; never waits. */
  virtual size_t read(uint8_t* out, size_t capacity) = 0;
  virtual bool connected() = 0;
  virtual void close() = 0;
  /** The first 16 bytes of HMAC-SHA256 of `data` with the owner's key.
   *  False when the hash failed: no message can be checked then. */
  virtual bool sign(const uint8_t* data, size_t size, uint8_t out[kRelayTagLen]) = 0;

 protected:
  ~RelayPort() = default;
};

/** One connection to the relay after another, and the checks of its frames. */
class RelaySession {
 public:
  // The relay sends a frame at least every 5 s.
  static constexpr uint32_t kSilentMs = 20000;
  static constexpr uint32_t kFirstRetryMs = 5000;
  static constexpr uint32_t kLongestRetryMs = 60000;

  /** Close the connection and forget the problem (switched off). */
  void stop(RelayPort& port) {
    if (link_ == RelayLink::Online) port.close();
    link_ = RelayLink::Off;
    problem_ = RelayProblem::None;
    retryMs_ = 0;
  }

  /**
   * One step: connect when it is time to, or read at most one frame. When
   * several have come, the next steps read them in order, so a later frame
   * never hides an alert that came before it.
   *
   * @param now        millis().
   * @param epoch      the time of day in seconds since 1970.
   * @param connectFits false: no connecting now (an alert check is near).
   * @param request    the place watched now; another one connects again.
   * @param level      the last level received in this step.
   * @return true when `level` was received: evidence for that place.
   */
  bool service(uint32_t now, uint32_t epoch, bool connectFits, const RelayRequest& request,
               RelayPort& port, RegionalEvidence& level) {
    if (link_ == RelayLink::Online && !request.same(request_)) stop(port);
    if (link_ != RelayLink::Online) {
      if (connectFits && (link_ == RelayLink::Off || now - since_ >= retryMs_))
        connect(now, request, port);
      return false;
    }
    used_ += uint8_t(port.read(frame_ + used_, kRelayFrameLen - used_));
    if (used_ < kRelayFrameLen) {
      if (!port.connected()) fail(now, RelayProblem::Closed, port);
      else if (now - since_ >= kSilentMs) fail(now, RelayProblem::Silent, port);
      return false;
    }
    used_ = 0;
    const RelayProblem wrong = take(epoch, port, level);
    if (wrong != RelayProblem::None && wrong != RelayProblem::NoData) {
      fail(now, wrong, port);
      return false;
    }
    problem_ = wrong;
    since_ = now;
    retryMs_ = 0;
    ++frames_;
    return wrong == RelayProblem::None;
  }

  /** Close the connection for `why` and try again after a pause. */
  void fail(uint32_t now, RelayProblem why, RelayPort& port) {
    port.close();
    link_ = RelayLink::Waiting;
    problem_ = why;
    since_ = now;
    retryMs_ = !retryMs_ ? kFirstRetryMs
               : retryMs_ >= kLongestRetryMs / 2 ? kLongestRetryMs : retryMs_ * 2;
  }

  RelayLink link() const { return link_; }
  RelayProblem problem() const { return problem_; }
  /** Good frames so far. */
  uint32_t frames() const { return frames_; }

 private:
  void connect(uint32_t now, const RelayRequest& request, RelayPort& port) {
    if (!port.open(request)) { fail(now, RelayProblem::Connect, port); return; }
    link_ = RelayLink::Online;
    problem_ = RelayProblem::None;
    request_ = request;
    since_ = now;
    used_ = 0;
  }

  // Check the frame in frame_. The signature covers the request too, so a
  // frame about another place is refused.
  RelayProblem take(uint32_t epoch, RelayPort& port, RegionalEvidence& level) {
    uint8_t text[kRelayRequestMax + kRelayBodyLen], tag[kRelayTagLen];
    memcpy(text, request_.bytes, request_.size);
    memcpy(text + request_.size, frame_, kRelayBodyLen);
    if (!port.sign(text, request_.size + kRelayBodyLen, tag)) return RelayProblem::Signature;
    const bool head = frame_[0] == 'U' && frame_[1] == 'S' && frame_[2] == 'P' &&
                      frame_[3] == 'A' && frame_[4] == kRelayVersion;
    if (!head || memcmp(tag, frame_ + kRelayBodyLen, kRelayTagLen))
      return RelayProblem::Signature;
    uint64_t sent = 0;
    for (size_t i = 8; i < kRelayBodyLen; ++i) sent = sent << 8 | frame_[i];
    const uint64_t sec = sent / 1000;
    if (sec + kRelayClockSec < epoch || sec > uint64_t(epoch) + kRelayClockSec || sent <= lastSent_)
      return RelayProblem::Clock;
    lastSent_ = sent;
    const uint8_t sentLevel = frame_[5];
    if (sentLevel > 2) return RelayProblem::NoData;   // the relay cannot confirm an all-clear
    level = RegionalEvidence::Unknown;                // no alert
    if (sentLevel == 1) level = RegionalEvidence::Warning;
    if (sentLevel == 2) level = RegionalEvidence::Active;
    return RelayProblem::None;
  }

  uint64_t lastSent_ = 0;   // time of the newest frame: older ones are refused
  RelayRequest request_;
  uint8_t frame_[kRelayFrameLen] = {};
  uint8_t used_ = 0;
  uint32_t since_ = 0;      // the last frame, or the end of the last connection
  uint32_t retryMs_ = 0;
  uint32_t frames_ = 0;
  RelayLink link_ = RelayLink::Off;
  RelayProblem problem_ = RelayProblem::None;
};

/** The state of a Kyiv alert check in the words of the regional one. */
inline RegionalDisplay displayOf(Alert alert) {
  if (alert == Alert::Clear) return RegionalDisplay::Clear;
  if (alert == Alert::Active) return RegionalDisplay::ReportedActive;
  if (alert == Alert::StaleActive) return RegionalDisplay::StaleActive;
  return RegionalDisplay::Unknown;
}

/** ... and back: what the screen and the brightness go by. */
inline Alert alertOf(RegionalDisplay display) {
  using D = RegionalDisplay;
  if (display == D::Clear) return Alert::Clear;
  if (display == D::ReportedWarning || display == D::ReportedActive) return Alert::Active;
  if (display == D::StaleWarning || display == D::StaleActive) return Alert::StaleActive;
  return Alert::Unknown;
}

/**
 * Joins what the panel's own source and the relay say about one place.
 *
 * A fresh alert of either is shown, red before yellow. When the source
 * that reported it falls silent, the other one's all-clear is believed
 * only after kHoldMs: that one may just be slower to learn of the alert.
 */
class AlertBlend {
 public:
  static constexpr uint32_t kHoldMs = 120000;

  RegionalDisplay join(RegionalDisplay own, RegionalDisplay relay, uint32_t now) const {
    const RegionalDisplay best = rank(own) >= rank(relay) ? own : relay;
    const RegionalDisplay other = best == own ? relay : own;
    if (rank(best) > rank(RegionalDisplay::Clear)) {
      reportedAt_ = now;
      held_ = true;
    } else if (held_ && now - reportedAt_ >= kHoldMs) {
      held_ = false;
    }
    const bool lost = other == RegionalDisplay::StaleActive || other == RegionalDisplay::StaleWarning;
    return best == RegionalDisplay::Clear && lost && held_ ? other : best;
  }

 private:
  static uint8_t rank(RegionalDisplay display) {
    if (display == RegionalDisplay::ReportedActive) return 5;
    if (display == RegionalDisplay::ReportedWarning) return 4;
    if (display == RegionalDisplay::Clear) return 3;
    if (display == RegionalDisplay::StaleActive) return 2;
    return display == RegionalDisplay::StaleWarning ? 1 : 0;
  }
  mutable uint32_t reportedAt_ = 0;   // when an alert was last reported
  mutable bool held_ = false;         // ... less than kHoldMs ago
};

/**
 * What the relay says about the place watched, joined with the panel's own
 * source. Exists only while the relay is switched on, so a panel without one
 * spends no memory on it.
 */
class RelayVoice {
 public:
  /**
   * Note one level. It has the same rules as the regional list: 30 s of
   * freshness, and an all-clear only after a whole minute of frames without
   * an alert.
   */
  void note(RegionalEvidence level, uint32_t now) {
    RegionalFrame frame;
    frame.evidence = level;
    frame.matched = frame.entries = level == RegionalEvidence::Unknown ? 0 : 1;
    frame.version = ++serial_;   // every frame is a new list
    state_.observe(state_.region(), frame, now);
  }
  RegionalDisplay state(uint32_t now, bool online = true) const {
    return state_.state(now, online);
  }
  /** What to show when the panel's own source says `own`. */
  RegionalDisplay join(RegionalDisplay own, uint32_t now, bool online = true) const {
    return blend_.join(own, state(now, online), now);
  }

 private:
  RegionalState state_;   // its region is not used: a frame is about one place
  AlertBlend blend_;
  uint32_t serial_ = 0;
};

}  // namespace uspmini

#if USP_MINI_ALERT_RELAY
struct RelaySettings;   // MiniRelaySettings.h
namespace uspmini {
/** One step of the connection; called from the main loop. */
void relayService(const RelaySettings* settings);   // nullptr: never set up
/** True while the connection to the relay is open. */
bool relayOnline();
/** Good messages of the relay since it was switched on. */
uint32_t relayFrames();
RelayProblem relayProblem(const RelaySettings* settings);
}  // namespace uspmini
#endif
