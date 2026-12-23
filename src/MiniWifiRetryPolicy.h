#pragma once
#include <stdint.h>

namespace uspmini {

// Timing rules for joining Wi-Fi. Only arithmetic on millis() values: no
// SDK calls, no allocation, no flash writes, so it is tested on a computer
// (tests/test_wifi_retry_policy.cpp). Times are in milliseconds and stay
// correct when millis() wraps around.
//
// One object serves one job at a time: the time limit of a running join
// attempt (start), or the pause before the next attempt (retryLater).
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

}  // namespace uspmini
