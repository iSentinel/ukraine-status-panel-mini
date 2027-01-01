#pragma once
#include <stdint.h>

namespace uspmini {

// Time limit of one join: long for a network the boot scan saw (and for a
// single saved network), short for a hidden or out-of-range one.
constexpr uint32_t kWifiJoinBudgetMs = 30000;
constexpr uint32_t kWifiUnseenBudgetMs = 8000;

// The saved networks whose join gets the long limit: bit i for network i.
// `count`: saved networks (at most 8). `found`: the result of the scan at
// the start, below 0 when it failed. `seen`: the saved networks it found.
//
// A failed scan does not tell which networks are there (issue 476). Then the
// first saved one gets the long limit, as if it had been seen. The others
// keep the short one, so the setup hotspot still comes in time.
inline uint8_t longJoins(uint8_t count, int found, uint8_t seen) {
  return count == 1 || found < 0 ? 1 : seen;
}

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
  Restart,  // joined: restart into normal operation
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

// What the caller has to do after LinkRetry::step().
enum class LinkStep : uint8_t {
  None,   // nothing
  Again,  // join the same network again
  Next,   // join the next saved network
  Radio,  // switch the radio off and on, then join the same network
};

// Normal operation: the connection dropped. The Wi-Fi library tries to come
// back by itself; this class decides when the panel starts a new join.
//
// A new join breaks off the one that is running. So none starts while the
// router has accepted the panel and only the address is missing, for at
// most kDhcpGraceMs (issues 42 and 436). On the ESP8266 the pauses between
// joins grow, so that a slow join has time to finish. The ESP32 needs no
// growing pauses: its driver refuses a join while one is running
// (ESP_ERR_WIFI_CONN) and carries on with it.
//
// A radio that stays without the network for long may be stuck itself: one
// Ultra was offline until it was restarted (issue 436). So the ESP8266 also
// switches the radio off and on every kRadioMs. The panel keeps running and
// shows the clock, which a restart without the network would not do.
//
// `LastPause`: the longest pause, as an index of kPausesMs.
// `RestartRadio`: true to switch the radio off and on as well.
template <uint8_t LastPause, bool RestartRadio>
class LinkRetryOf {
 public:
  // Call on every pass of the main loop. `connected`: the panel has an
  // address. `associated`: the router accepted the panel (the address may
  // still be missing); false again after the start of a new join.
  // `networks`: how many networks are saved.
  LinkStep step(uint32_t now, bool connected, bool associated, uint8_t networks) {
    if (connected) {
      down_ = false;
      return LinkStep::None;
    }
    if (!down_) {
      down_ = true;
      radioAt_ = now;
      newNetwork(now);
    }
    if (waitsForAddress(now, associated)) return LinkStep::None;
    if (RestartRadio && now - radioAt_ >= kRadioMs) {
      radioAt_ = now;
      newNetwork(now);
      return LinkStep::Radio;
    }
    if (networks > 1 && now - since_ >= kNextNetworkMs) {
      newNetwork(now);
      return LinkStep::Next;
    }
    if (now - tried_ < kPausesMs[pause_]) return LinkStep::None;
    if (pause_ < LastPause) ++pause_;
    newJoin(now);
    return LinkStep::Again;
  }

 private:
  static constexpr uint32_t kPausesMs[] = {10000, 20000, 30000};
  // How long one network is tried before the next saved one.
  static constexpr uint32_t kNextNetworkMs = 45000;
  static constexpr uint32_t kRadioMs = 600000;

  void newJoin(uint32_t now) {
    tried_ = now;
    accepted_ = false;
  }
  void newNetwork(uint32_t now) {
    since_ = now;
    pause_ = 0;
    newJoin(now);
  }
  // Counted from the first time the router accepted the panel in this join:
  // a connection that comes and goes does not make the wait longer.
  bool waitsForAddress(uint32_t now, bool associated) {
    if (!associated) return false;
    if (!accepted_) {
      accepted_ = true;
      acceptedAt_ = now;
    }
    return now - acceptedAt_ < WifiRetryPolicy::kDhcpGraceMs;
  }

  uint32_t since_ = 0;        // when the tries of this network began
  uint32_t tried_ = 0;        // when the last join began, or the drop
  uint32_t radioAt_ = 0;      // when the radio was last switched off and on, or the drop
  uint32_t acceptedAt_ = 0;   // when the router accepted the panel
  uint8_t pause_ = 0;         // index of the pause before the next join
  bool down_ = false;         // the panel has no address
  bool accepted_ = false;     // acceptedAt_ is from this join
};

using LinkRetry = LinkRetryOf<2, true>;          // ESP8266: 10, 20, then 30 s
using SteadyLinkRetry = LinkRetryOf<0, false>;   // ESP32: always 10 s

// ESP32: go to another saved network. While a join is running the driver
// refuses the settings of another network (ESP_ERR_WIFI_STATE), and after a
// drop its own tries follow one another. So end the running join first.
// `radio` is the core's WiFi object, `join` starts the new join.
template <class Radio, class Join>
void joinOther(Radio& radio, Join join) {
  radio.disconnect();
  join();
}

}  // namespace uspmini
