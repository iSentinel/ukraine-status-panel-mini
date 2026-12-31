#pragma once
// Battery of a board with the AXP2101 power chip: its state, the charge of
// the last 24 hours and how long the battery will still last.
//
// The chip gives the charge in percent, the voltage, and if it charges. It
// does not measure the current, so the remaining time comes from how fast
// the charge has fallen since the USB power was lost.
//
// Pure rules: the board code reads the registers over I2C and gives them to
// this file. Tests: tests/test_battery.cpp.
#include <stdint.h>

namespace uspmini {
struct BatteryState {
  bool present = false;    // a battery is connected
  bool external = false;   // USB power is there
  bool charging = false;
  uint8_t percent = 0;     // 0..100
  uint16_t millivolts = 0;
};

/**
 * State from the registers of the AXP2101 (register numbers from XPowersLib).
 *
 * @param status1 register 0x00
 * @param status2 register 0x01
 * @param high,low registers 0x34 and 0x35, the battery voltage
 * @param charge  register 0xA4, the charge in percent
 */
inline BatteryState batteryState(uint8_t status1, uint8_t status2, uint8_t high, uint8_t low,
                                 uint8_t charge) {
  BatteryState s;
  s.external = (status1 & 0x20) && !(status2 & 0x08);
  s.present = (status1 & 0x08) && charge <= 100;   // more than 100 is a failed reading
  if (!s.present) return s;
  s.charging = (status2 >> 5) == 1;
  s.percent = charge;
  s.millivolts = uint16_t((high & 0x1F) << 8 | low);
  return s;
}

/** The charge every 15 minutes, for the picture of the last 24 hours. */
class BatteryDay {
 public:
  static constexpr uint8_t kPoints = 96;
  static constexpr uint32_t kStepMs = 15UL * 60 * 1000;
  static constexpr uint8_t kUnknown = 255;

  /** Call it often; it keeps one value in 15 minutes. */
  void note(uint32_t now, const BatteryState& s) {
    if (count_ && uint32_t(now - last_) < kStepMs) return;
    last_ = now;
    points_[next_] = s.present ? s.percent : kUnknown;
    next_ = uint8_t((next_ + 1) % kPoints);
    if (count_ < kPoints) ++count_;
  }
  uint8_t count() const { return count_; }
  /** Value number `i`, 0 is the oldest; kUnknown when there was no battery. */
  uint8_t at(uint8_t i) const {
    return i < count_ ? points_[(next_ + kPoints - count_ + i) % kPoints] : kUnknown;
  }

 private:
  uint8_t points_[kPoints] = {};
  uint8_t next_ = 0, count_ = 0;
  uint32_t last_ = 0;
};

/** Time without USB power, and how long the battery will still last. */
class BatteryRun {
 public:
  void note(uint32_t now, const BatteryState& s) {
    now_ = now;
    percent_ = s.percent;
    if (!s.present || s.external) { running_ = false; return; }
    if (running_) return;
    running_ = true;
    began_ = now;
    first_ = s.percent;
  }
  bool running() const { return running_; }
  uint32_t minutes() const { return running_ ? uint32_t(now_ - began_) / 60000 : 0; }
  /** Minutes left, or -1 while the charge has fallen too little to tell. */
  int32_t minutesLeft() const {
    const uint32_t gone = minutes();
    if (gone < kMinMinutes || percent_ + kMinFall > first_) return -1;
    return int32_t(gone * percent_ / uint32_t(first_ - percent_));
  }

 private:
  static constexpr uint32_t kMinMinutes = 10;
  static constexpr uint8_t kMinFall = 3;
  bool running_ = false;
  uint32_t began_ = 0, now_ = 0;
  uint8_t first_ = 0, percent_ = 0;
};
}  // namespace uspmini
