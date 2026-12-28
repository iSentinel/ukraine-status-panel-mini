// DeadLinkRecovery.h - what the panel does about a connection that is dead
// although Wi-Fi still says "connected" (KeepAliveGuard.h, issue 333).
//
// First it joins the network again. When it is not back on the network
// 3 minutes after the first try, it restarts. More tries, or a Wi-Fi library
// that goes on saying "connected", never move that moment.
//
// The alert checks may ask for a new join too (LinkWatch in MiniLinkWatch.h).
// That one is less urgent: mayRejoin() holds it back for 5 minutes after
// every join, whoever asked for it, so also while this recovery runs.
// No Arduino code in here: tests/test_dead_link_recovery.cpp runs it on a
// computer.
#pragma once
#include <stdint.h>

namespace uspmini {

enum class DeadLinkStep : uint8_t {
  None,     // nothing to do
  Rejoin,   // drop the connection and join again, then call rejoined()
  Restart,  // not back in time: restart the panel
};

class DeadLinkRecovery {
 public:
  // Call it often. `now`: milliseconds since the start. `connected`: Wi-Fi
  // says it is connected. `silent`: the router has stopped answering.
  DeadLinkStep step(uint32_t now, bool connected, bool silent) {
    if (active_ && now - since_ >= kRestartMs) return DeadLinkStep::Restart;
    if (!connected) return DeadLinkStep::None;   // netLoop() keeps joining
    const bool again = refused_ && now - tried_ >= kRetryMs;
    if (!silent && !again) return DeadLinkStep::None;
    if (!active_) since_ = now;
    active_ = true;
    tried_ = now;
    return DeadLinkStep::Rejoin;
  }
  // The answer of the Wi-Fi library to a new join. After a "no" the next try
  // comes 10 seconds later.
  void rejoined(bool accepted) { refused_ = !accepted; }
  // The panel has an address again: all is well.
  void online(uint32_t now) {
    active_ = refused_ = false;
    joining(now);
  }
  // A new join starts or has just ended: the 5 minutes count from here.
  void joining(uint32_t now) {
    joined_ = true;
    joinedAt_ = now;
  }
  // May the alert checks ask for a new join now?
  bool mayRejoin(uint32_t now) const {
    return !joined_ || now - joinedAt_ >= kJoinPauseMs;
  }

 private:
  static constexpr uint32_t kRestartMs = 180000;
  static constexpr uint32_t kRetryMs = 10000;
  static constexpr uint32_t kJoinPauseMs = 300000;

  uint32_t since_ = 0;     // the first try
  uint32_t tried_ = 0;     // the last try
  uint32_t joinedAt_ = 0;  // the last join of any kind
  bool active_ = false;    // tried, and not back yet
  bool refused_ = false;   // the library refused the last try
  bool joined_ = false;    // there was a join since the start
};

}  // namespace uspmini
