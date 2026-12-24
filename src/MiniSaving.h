#pragma once
// Energy saving (docs/ENERGY_SAVING.md): the panel uses less while the
// night mode is on or while the battery of the UPS is low.
//
// While it saves, the clock has no seconds, the weather and the crypto
// prices are asked half as often, and on a low battery the backlight has an
// upper limit. Alerts are never touched: they are checked as often as
// always, and an alert gets its usual brightness and its usual screen.
//
// The charge comes from a home server (the "battery" layout of the Home
// server screen, MiniWidget.h). A charge that is not known never starts
// the saving.
//
// Only plain rules here, so a computer can test them (tests/test_saving.cpp).
#include <stdint.h>

// In every build unless it sets -D USP_MINI_SAVING=0.
#ifndef USP_MINI_SAVING
#define USP_MINI_SAVING 1
#endif

namespace uspmini {

/** Why the panel saves energy now. */
enum class Saving : uint8_t { Off, Night, Battery };

// The charge that switches the saving on, percent; 0: the battery is not
// looked at.
constexpr bool validSavingCharge(int value) { return value == 0 || (value >= 5 && value <= 90); }
constexpr bool validSavingLevel(int value) { return value >= 0 && value <= 100; }
constexpr uint8_t kSavingLevelDefault = 10;
// The saving ends only this much above the chosen charge, so a charge that
// goes one percent up and down does not switch the screen each time.
constexpr int kSavingMargin = 5;
// When the charge is not sent any more, a saving that is on stays on this
// long. Then the panel works as usual again.
constexpr uint32_t kChargeHoldMs = 600000;   // ten minutes
constexpr int kNoCharge = -1;                // the charge is not known

/** Decides whether the panel saves energy now. */
class PowerSaving {
 public:
  /**
   * Call on every pass of the main loop.
   *
   * @param night  save now because of the night: the owner wants it and the
   *               night mode is on.
   * @param below  the chosen charge in percent, 0: ignore the battery.
   * @param charge the charge now in percent, kNoCharge when not known.
   * @param now    millis().
   */
  void update(bool night, uint8_t below, int charge, uint32_t now) {
    charge_ = int8_t(charge);
    if (!below) low_ = false;
    else if (charge >= 0) {
      low_ = charge < (low_ ? below + kSavingMargin : below);
      knownAt_ = now;
    } else if (low_ && now - knownAt_ >= kChargeHoldMs) low_ = false;
    state_ = low_ ? Saving::Battery : night ? Saving::Night : Saving::Off;
  }
  Saving state() const { return state_; }
  bool on() const { return state_ != Saving::Off; }
  /** The last charge given to update(), kNoCharge when not known. */
  int charge() const { return charge_; }

 private:
  uint32_t knownAt_ = 0;   // millis() of the last known charge
  int8_t charge_ = kNoCharge;
  bool low_ = false;       // the battery is low
  Saving state_ = Saving::Off;
};

}  // namespace uspmini
