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
// It also restarts when memory runs out while the panel is off the network
// (issue 431). Then the Wi-Fi library keeps what it cannot send, about
// 700 bytes a second, and crashes the panel after 45 seconds. After a crash
// the panel starts in safe mode and shows no alerts for 3 minutes. After a
// restart on purpose it is back in seconds.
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
  // `heap`: free memory, in bytes.
  DeadLinkStep step(uint32_t now, bool connected, bool silent, uint32_t heap) {
    if (memoryRunsOut(now, connected, heap)) return DeadLinkStep::Restart;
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
    active_ = refused_ = low_ = false;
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
  // Without a network no download runs, and 27 KB or more are free.
  static constexpr uint32_t kLowHeap = 16000;
  static constexpr uint32_t kLowMs = 2000;
  bool memoryRunsOut(uint32_t now, bool connected, uint32_t heap) {
    const bool low = !connected && heap < kLowHeap;
    if (low && !low_) lowSince_ = now;
    low_ = low;
    return low && now - lowSince_ >= kLowMs;
  }

  static constexpr uint32_t kRestartMs = 180000;
  static constexpr uint32_t kRetryMs = 10000;
  static constexpr uint32_t kJoinPauseMs = 300000;

  uint32_t since_ = 0;     // the first try
  uint32_t tried_ = 0;     // the last try
  uint32_t joinedAt_ = 0;  // the last join of any kind
  uint32_t lowSince_ = 0;  // when memory became low without a network
  bool low_ = false;       // it is low now
  bool active_ = false;    // tried, and not back yet
  bool refused_ = false;   // the library refused the last try
  bool joined_ = false;    // there was a join since the start
};

}  // namespace uspmini
