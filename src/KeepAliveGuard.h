// KeepAliveGuard.h - the panel goes on working when the Wi-Fi library has
// no free buffer for a keep-alive message (issue 333). ESP8266 panel only.
//
// When the router has not confirmed a single message for 10 seconds, the
// Wi-Fi library sends it a short empty one, and another one every 10 seconds
// until the router confirms something. For such messages the library has 8
// small buffers. When all 8 are in use at that moment, the library stops on
// purpose in an endless loop, and the watchdog restarts the panel.
//
// With this guard the library then gets a spare message that is never sent.
// It takes no heap memory and waits for nothing. A short silence of the
// router now passes without a restart.
//
// If nothing changes for three such messages in a row, the connection is
// dead although it still looks connected. The panel then joins the network
// again, and restarts on purpose when it is not back after 3 minutes
// (DeadLinkRecovery.h): alerts must not wait longer.
#pragma once
#include <stdint.h>

namespace keepalive {

// Counts the keep-alive messages that were left out one after another.
class SkipRun {
 public:
  // One more message was left out at `now` (milliseconds since the start).
  void note(uint32_t now) {
    count_ = ongoing(now) ? count_ + 1 : 1;
    last_ = now;
  }
  // The connection ended: the next one starts without old silences.
  void reset() { count_ = 0; }
  // True when the router has been silent for about 30 seconds or longer.
  bool dead(uint32_t now) const { return count_ >= kDeadCount && ongoing(now); }

 private:
  static constexpr uint32_t kDeadCount = 3;
  // The library asks every 10 seconds; after a longer pause the router has
  // confirmed something in between.
  static constexpr uint32_t kPauseMs = 15000;
  bool ongoing(uint32_t now) const { return count_ && now - last_ < kPauseMs; }

  uint32_t count_ = 0;
  uint32_t last_ = 0;
};

// How many keep-alive messages were left out since the panel started.
uint32_t skipped();

// True when the panel must join the network again (see above).
bool connectionDead();

// Call when the connection to the router ends. skipped() keeps its number.
void connectionLost();

}  // namespace keepalive
