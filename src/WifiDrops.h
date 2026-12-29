// Losses of the home Wi-Fi on the ESP32 boards.
//
// The ESP32 boards have no Wi-Fi journal (WifiLog.h), so after a pause in the
// alert checks nobody could tell whether the network was gone, and why. This
// class counts the losses since the start and keeps the last few of them for
// /api/status. It only watches: no decision of the panel depends on it.
//
// The caller gives it numbers in the main loop, so nothing here is shared
// with the Wi-Fi task. No Arduino code in here: tests/test_wifi_drops.cpp
// runs it on a computer. No network names and no addresses are kept.
#pragma once
#include <stdint.h>

namespace uspmini {

// What the Wi-Fi library says now.
struct WifiSeen {
  bool connected = false;   // the panel has an address
  bool accepted = false;    // the router accepted the panel, maybe no address yet
  uint16_t reason = 0;      // reason code of the last disconnect, 0: none yet
  uint32_t fails = 0;       // disconnects since the start, failed joins included
};

// One loss of the network that is over.
struct WifiDrop {
  uint32_t at = 0;          // millis() when it began
  uint32_t ms = 0;          // how long the panel had no address
  uint32_t addressMs = 0;   // the part of it after the router accepted the panel
  uint32_t fails = 0;       // disconnects in it, the first one included
  uint16_t reason = 0;      // reason code of the first disconnect
  uint16_t lastReason = 0;  // and of the last one
  uint16_t joins = 0;       // new joins that the panel itself started
  uint16_t moves = 0;       // how many of them went to another saved network
};

class WifiDrops {
 public:
  static constexpr uint8_t kKept = 4;

  // Call on every pass of the main loop, once the panel was connected.
  void step(uint32_t now, const WifiSeen& seen) {
    if (seen.connected) {
      if (down_) finish(now);
      fails_ = seen.fails;
      return;
    }
    if (!down_) {
      down_ = true;
      open_ = WifiDrop{};
      open_.at = now;
    }
    open_.fails = seen.fails - fails_;
    if (open_.fails) {
      if (!open_.reason) open_.reason = seen.reason;
      open_.lastReason = seen.reason;
    }
    if (seen.accepted && !accepted_) acceptedAt_ = now;
    accepted_ = seen.accepted;
  }

  // The panel itself starts a new join; `other`: with another saved network.
  void joining(bool other) {
    ++open_.joins;
    if (other) ++open_.moves;
  }

  uint32_t count() const { return count_; }
  uint32_t longestMs() const { return longestMs_; }
  // How many losses are kept, and the loss `i` of them, the oldest first.
  uint8_t kept() const { return count_ < kKept ? uint8_t(count_) : kKept; }
  const WifiDrop& at(uint8_t i) const { return drops_[(count_ - kept() + i) % kKept]; }

 private:
  void finish(uint32_t now) {
    open_.ms = now - open_.at;
    if (accepted_) open_.addressMs = now - acceptedAt_;
    if (open_.ms > longestMs_) longestMs_ = open_.ms;
    drops_[count_ % kKept] = open_;
    ++count_;
    down_ = accepted_ = false;
  }

  WifiDrop drops_[kKept];
  WifiDrop open_;             // the loss that goes on now
  uint32_t count_ = 0;
  uint32_t longestMs_ = 0;
  uint32_t fails_ = 0;        // WifiSeen::fails while the panel was connected
  uint32_t acceptedAt_ = 0;   // when the router accepted the panel last
  bool down_ = false;
  bool accepted_ = false;
};

}  // namespace uspmini
