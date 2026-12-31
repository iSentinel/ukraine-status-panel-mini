// Losses of the home Wi-Fi.
//
// The ESP32 boards have no Wi-Fi journal (WifiLog.h), so after a pause in the
// alert checks nobody could tell whether the network was gone, and why. This
// class counts the losses since the start and keeps the last few of them for
// /api/status. The Ultra keeps only the last one, for the event history
// (MiniEventLog.h). The class only watches: no decision of the panel depends
// on it.
//
// The Wi-Fi events feed it with the time of each event, so a loss is also
// seen when the main loop is busy with a download from its start to its end.
// On the ESP32 the events come from another task: the caller protects every
// call with a lock and reads a copy (Net.cpp). No Arduino code in here:
// tests/test_wifi_drops.cpp runs it on a computer. No network names and no
// addresses are kept.
#pragma once
#include <stdint.h>

namespace uspmini {

// One loss of the network that is over.
struct WifiDrop {
  uint32_t at = 0;          // millis() when it began
  uint32_t ms = 0;          // how long the panel had no address
  uint32_t addressMs = 0;   // the part of it after the router accepted the panel
  uint32_t fails = 0;       // failures in it, the first disconnect included
  uint16_t reason = 0;      // reason code of the first counted disconnect
  uint16_t lastReason = 0;  // and of the last counted one; 0: none
  uint16_t joins = 0;       // new joins that the panel itself started
  uint16_t moves = 0;       // how many of them went to another saved network
};

// What the event history needs to know: the last loss that is over, and the
// one that goes on now. Times are millis().
struct WifiLosses {
  uint32_t ended = 0;       // losses that are over, since the start
  uint32_t at = 0;          // when the last of them began
  uint32_t ms = 0;          // and how long it was
  uint32_t downAt = 0;      // when the loss that goes on now began
  uint8_t reason = 0;       // reason code of the last loss that is over
  uint8_t downReason = 0;   // and of the one that goes on
  bool down = false;        // a loss goes on now
};

// `Kept`: how many losses are kept.
template <uint8_t Kept>
class WifiDropsOf {
 public:
  static constexpr uint8_t kKept = Kept;

  // The connection ended, or a join failed.
  // During a loss the core and the panel end every failed join themselves
  // before the next one. That (8 and 36) is no failure, and it would hide
  // the reason that the router or the radio gave.
  void disconnected(uint32_t now, uint16_t reason) {
    accepted_ = false;
    if (down_ && (reason == 8 || reason == 36)) return;
    begin(now);
    if (!down_) return;
    if (!open_.fails++) open_.reason = reason;
    open_.lastReason = reason;
  }

  // The router accepted the panel; the address comes later.
  void accepted(uint32_t now) {
    accepted_ = true;
    acceptedAt_ = now;
  }

  // The address is gone, but the router still keeps the panel.
  void addressLost(uint32_t now) {
    if (!down_) acceptedAt_ = now;
    begin(now);
  }

  // The panel has an address (again).
  void gotAddress(uint32_t now) {
    if (down_) finish(now);
    online_ = true;
  }

  // The panel itself starts a new join; `other`: with another saved network.
  void joining(bool other) {
    if (!down_) return;
    ++open_.joins;
    if (other) ++open_.moves;
  }

  uint32_t count() const { return count_; }
  uint32_t longestMs() const { return longestMs_; }
  // How many losses are kept, and the loss `i` of them, the oldest first.
  uint8_t kept() const { return count_ < kKept ? uint8_t(count_) : kKept; }
  const WifiDrop& at(uint8_t i) const { return drops_[(count_ - kept() + i) % kKept]; }

  // The losses for the event history. All known reason codes are below 255.
  WifiLosses losses() const {
    WifiLosses out;
    out.ended = count_;
    if (count_) {
      const WifiDrop& last = at(uint8_t(kept() - 1));
      out.at = last.at;
      out.ms = last.ms;
      out.reason = last.reason < 255 ? uint8_t(last.reason) : 255;
    }
    out.down = down_;
    out.downAt = open_.at;
    out.downReason = open_.reason < 255 ? uint8_t(open_.reason) : 255;
    return out;
  }

 private:
  // A loss begins. The joins before the first address are none.
  void begin(uint32_t now) {
    if (!online_) return;
    online_ = false;
    down_ = true;
    open_ = WifiDrop{};
    open_.at = now;
  }

  void finish(uint32_t now) {
    open_.ms = now - open_.at;
    if (accepted_) open_.addressMs = now - acceptedAt_;
    if (open_.ms > longestMs_) longestMs_ = open_.ms;
    drops_[count_ % kKept] = open_;
    ++count_;
    down_ = false;
  }

  WifiDrop drops_[kKept];
  WifiDrop open_;             // the loss that goes on now
  uint32_t count_ = 0;
  uint32_t longestMs_ = 0;
  uint32_t acceptedAt_ = 0;   // when the router accepted the panel last
  bool online_ = false;       // the panel has an address
  bool down_ = false;         // `open_` is running
  bool accepted_ = false;
};

using WifiDrops = WifiDropsOf<4>;

}  // namespace uspmini
