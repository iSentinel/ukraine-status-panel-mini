#pragma once
#include <stdint.h>

namespace uspmini {

// Time limit of one join: long for a network the boot scan saw (and for a
// single saved network), short for a hidden or out-of-range one.
constexpr uint32_t kWifiJoinBudgetMs = 30000;
constexpr uint32_t kWifiUnseenBudgetMs = 8000;

// Timing rules for joining Wi-Fi. Only arithmetic on millis() values: no
// SDK calls, no allocation, no flash writes, so it is tested on a computer
// (tests/test_wifi_retry_policy.cpp). Times are in milliseconds and stay
// correct when millis() wraps around.
//
// One object serves one job at a time: the time limit of a running join
// attempt (start), or the pause before the next attempt (retryLater).
// SetupRetry below uses it for the setup-mode attempts.
struct WifiRetryPolicy {
  // Pause before the next setup-mode attempt: short at first, doubled after
  // every attempt, never longer than the 90 s the panel always used.
  static constexpr uint32_t kFirstPauseMs = 15000;
  static constexpr uint32_t kMaxPauseMs = 90000;
  // Extra wait, given once per attempt, when the router has accepted the
  // panel but has not handed out an address yet.
  static constexpr uint32_t kDhcpGraceMs = 30000;

  uint32_t deadline = 0;             // millis() at which the current wait ends
  uint32_t pause = kFirstPauseMs;    // length of the next pause
  bool graceUsed = false;            // the extra wait was already given

  // True once the current wait is over.
  bool expired(uint32_t now) const {
    return static_cast<int32_t>(now - deadline) >= 0;
  }

  // A join attempt begins and may take `budgetMs`.
  void start(uint32_t now, uint32_t budgetMs) {
    deadline = now + budgetMs;
    graceUsed = false;
  }

  // Call when the attempt has run out of time. Returns true, once per
  // attempt, when it gets the extra wait because the panel is associated
  // (`associated`) and only the address is missing.
  bool extendDhcp(uint32_t now, bool associated) {
    if (!expired(now) || !associated || graceUsed) return false;
    graceUsed = true;
    deadline = now + kDhcpGraceMs;
    return true;
  }

  // The attempt is over: wait before the next one. With `soon` the pause
  // starts short and doubles each time; without it the long pause is used
  // from now on.
  void retryLater(uint32_t now, bool soon) {
    if (!soon) pause = kMaxPauseMs;
    deadline = now + pause;
    pause = pause >= kMaxPauseMs / 2 ? kMaxPauseMs : pause * 2;
  }
};

// What the caller has to do after SetupRetry::step().
enum class SetupStep : uint8_t {
  None,     // nothing
  Join,     // start joining network()
  Fail,     // the attempt ran out of time: note the failure, disconnect
  Abort,    // a hotspot client arrived: disconnect, note nothing
  Restart,  // joined: restart into normal operation
};

// Setup mode: the hotspot is up and the saved networks are tried again in
// the background, one at a time. This class decides when; the caller talks
// to the Wi-Fi driver (netLoop in Net.cpp).
//
// A network the boot scan did not find (a router that is still starting
// after a power cut) is tried again soon. One that was found and still
// refused the panel (wrong password, no address) waits the long pause:
// every attempt takes the radio off the hotspot channel, and the owner
// needs the hotspot to fix the settings.
class SetupRetry {
 public:
  // Setup mode starts. `count` saved networks (at most 8). Bit i of
  // `inRange`: the boot scan found network i. Bit i of `longJoin`: its
  // join gets the long time limit, as it did at boot.
  void begin(uint32_t now, uint8_t count, uint8_t inRange, uint8_t longJoin) {
    count_ = count;
    inRange_ = inRange;
    longJoin_ = longJoin;
    active_ = false;
    current_ = count ? uint8_t(count - 1) : 0;   // the first attempt is network 0
    pause(now);
  }

  // The network of the last Join or Fail.
  uint8_t network() const { return current_; }

  // Call on every pass of the main loop. `busy`: a client is on the
  // hotspot. `connected`: the join succeeded. `associated`: the router
  // accepted the panel (the address may still be missing).
  SetupStep step(uint32_t now, bool busy, bool connected, bool associated) {
    if (!count_) return SetupStep::None;
    if (!active_) return idleStep(now, busy);
    if (connected) return SetupStep::Restart;
    if (!busy) {
      if (timer_.extendDhcp(now, associated)) return SetupStep::None;
      if (!timer_.expired(now)) return SetupStep::None;
    }
    active_ = false;
    pause(now);
    return busy ? SetupStep::Abort : SetupStep::Fail;
  }

 private:
  uint8_t next() const { return uint8_t((current_ + 1) % count_); }
  bool inMask(uint8_t mask, uint8_t index) const { return (mask >> index) & 1; }

  // Wait before the next attempt; short only when the next network was not
  // found by the boot scan.
  void pause(uint32_t now) {
    timer_.retryLater(now, count_ && !inMask(inRange_, next()));
  }

  // No attempt is running: start one when the pause is over and nobody is
  // on the hotspot.
  SetupStep idleStep(uint32_t now, bool busy) {
    if (busy || !timer_.expired(now)) return SetupStep::None;
    current_ = next();
    timer_.start(now, inMask(longJoin_, current_) ? kWifiJoinBudgetMs
                                               : kWifiUnseenBudgetMs);
    active_ = true;
    return SetupStep::Join;
  }

  WifiRetryPolicy timer_;
  uint8_t count_ = 0;
  uint8_t current_ = 0;
  uint8_t inRange_ = 0;
  uint8_t longJoin_ = 0;
  bool active_ = false;
};

}  // namespace uspmini
