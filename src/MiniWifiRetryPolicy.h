#pragma once
#include <stdint.h>

namespace uspmini {

// Time limit of one join: long for a network the boot scan saw (and for a
// single saved network), short for a hidden or out-of-range one.
constexpr uint32_t kWifiJoinBudgetMs = 30000;
constexpr uint32_t kWifiUnseenBudgetMs = 8000;

// How long the use of the settings page keeps the setup-mode tries back
// while a device is on the panel's hotspot: 5 minutes after the last thing
// a person did there (opened the page, saved, looked for networks).
constexpr uint32_t kHotspotUseHoldMs = 300000;

// True when a setup-mode try must wait because a person is using the
// hotspot (issue 42). A try takes the radio off the hotspot channel for a
// few seconds and would drop that person. `clients`: devices on the
// hotspot. `usedAt`: millis() of the last use of the settings page, 0 when
// never (webPortalUsedAt()). A device that only sits on the hotspot, such
// as a phone that joined by itself or a forgotten page that only asks for
// the status, does not count: its requests do not move `usedAt`. So the
// tries wait at most 5 minutes after the last real use.
inline bool hotspotInUse(uint32_t now, uint8_t clients, uint32_t usedAt) {
  return clients > 0 && usedAt != 0 && now - usedAt < kHotspotUseHoldMs;
}

// Free memory a join from setup mode must leave, beyond what the alert
// check asks for, to be kept without a restart (issue 393). A restart gives
// the panel clean memory; going on without one is allowed only with this
// much room to spare, because the services of normal mode start on top.
constexpr uint32_t kKeepJoinMarginBytes = 4096;

// True when a join that worked in setup mode may be kept: the free memory
// (`freeHeap`) covers the alert check's need (`needFree`) plus the margin,
// and the largest free block (`maxBlock`) holds its biggest piece
// (`needBlock`). Otherwise the panel restarts, as before.
inline bool roomToKeepJoin(uint32_t freeHeap, uint32_t maxBlock,
                           uint32_t needFree, uint32_t needBlock) {
  return freeHeap >= needFree + kKeepJoinMarginBytes && maxBlock >= needBlock;
}

// What to do with a join that worked in setup mode, once the hotspot is
// off: keep it, or restart because of too little memory or a lost link.
enum class KeepJoin : uint8_t { Keep, LowMemory, LinkLost };

inline KeepJoin keepJoinDecision(bool room, bool connected) {
  if (!room) return KeepJoin::LowMemory;   // memory first: alerts need it
  return connected ? KeepJoin::Keep : KeepJoin::LinkLost;
}

// Timing rules for joining Wi-Fi. Only arithmetic on millis() values: no
// SDK calls, no allocation, no flash writes, so it is tested on a computer
// (tests/test_wifi_retry_policy.cpp). Times are in milliseconds and stay
// correct when millis() wraps around.
//
// One object serves one job at a time: the time limit of a running join
// attempt (start), or the pause before the next attempt (retryLater).
// SetupRetry below uses it for the setup-mode attempts.
struct WifiRetryPolicy {
  // Pause before a setup-mode attempt: 15 s before the first one, 30 s
  // before every later one. In setup mode the panel shows no alerts, so it
  // must notice soon that the network works again (issue 42).
  static constexpr uint32_t kFirstPauseMs = 15000;
  static constexpr uint32_t kNextPauseMs = 30000;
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

  // The attempt is over: wait before the next one.
  void retryLater(uint32_t now) {
    deadline = now + pause;
    pause = kNextPauseMs;
  }
};

// What the caller has to do after SetupRetry::step().
enum class SetupStep : uint8_t {
  None,     // nothing
  Join,     // start joining network()
  Fail,     // the attempt ran out of time: note the failure, disconnect
  Abort,    // a hotspot client arrived: disconnect, note nothing
  Restart,  // joined: go on in normal operation (with a restart if needed)
};

// Setup mode: the hotspot is up and the saved networks are tried again in
// the background, one at a time. This class decides when; the caller talks
// to the Wi-Fi driver (netLoop in Net.cpp).
//
// Every attempt takes the radio off the hotspot channel for a few seconds,
// and the owner needs the hotspot to fix the settings. So there is a pause
// between attempts, and none starts while a person uses the hotspot
// (hotspotInUse() above gives the caller's `busy`).
class SetupRetry {
 public:
  // Setup mode starts. `count` saved networks (at most 8). Bit i of
  // `longJoin`: the join of network i gets the long time limit, as it did
  // at boot.
  void begin(uint32_t now, uint8_t count, uint8_t longJoin) {
    count_ = count;
    longJoin_ = longJoin;
    active_ = false;
    current_ = count ? uint8_t(count - 1) : 0;   // the first attempt is network 0
    timer_.retryLater(now);
  }

  // The network of the last Join or Fail.
  uint8_t network() const { return current_; }

  // Call on every pass of the main loop. `busy`: a person uses the
  // hotspot (hotspotInUse()). `connected`: the join succeeded. `associated`: the router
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
    timer_.retryLater(now);
    return busy ? SetupStep::Abort : SetupStep::Fail;
  }

 private:
  uint8_t next() const { return uint8_t((current_ + 1) % count_); }
  bool inMask(uint8_t mask, uint8_t index) const { return (mask >> index) & 1; }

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
  uint8_t longJoin_ = 0;
  bool active_ = false;
};

}  // namespace uspmini
