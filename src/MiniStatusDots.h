#pragma once
// Small status dots in the top right corner of the clock, weather, power and
// voltage screens. From left to right: Wi-Fi, alerts, weather, power
// schedule, and (only when a Shelly is set) the Shelly voltage.
// Each dot is green (fine), yellow (old data or not known yet), red (not
// working) or gray (switched off or not set up).
#include <stdint.h>
#include "MiniAlertState.h"
#include "MiniPowerView.h"
#include "MiniShelly.h"

namespace uspmini {
enum class Dot : uint8_t { Off, Good, Old, Bad };

/** Everything the dots show, read from the panel's current state. */
struct StatusInputs {
  bool shown = true;          // the owner keeps the dots on this screen (Screens tab)
  bool wifi = false;          // connected to the home network
  bool alertsOn = false;      // alerts switched on in the web page
  Alert alert = Alert::Unknown;
  bool weatherOn = false;     // weather screen shown (so weather is fetched)
  bool weatherFresh = false;  // weather downloaded recently
  bool weatherSeen = false;   // weather downloaded at least once
  bool powerOn = false;       // power screen shown (so the plan is fetched)
  PowerViewState power = PowerViewState::Unknown;
  ShellyView shelly = ShellyView::Off;
};
constexpr unsigned kStatusDotCount = 5;
// statusDots() when no dot is drawn. Real dots never give this number: the
// Wi-Fi dot is always green or red.
constexpr uint16_t kStatusDotsHidden = 0;

inline Dot alertDot(const StatusInputs& in) {
  if (!in.alertsOn) return Dot::Off;
  if (in.alert == Alert::Clear) return Dot::Good;
  // An alert is going on: red, so it is seen even on a quiet screen.
  if (in.alert == Alert::Active || in.alert == Alert::StaleActive) return Dot::Bad;
  return Dot::Old;
}
inline Dot weatherDot(const StatusInputs& in) {
  if (!in.weatherOn) return Dot::Off;
  if (in.weatherFresh) return Dot::Good;
  return in.weatherSeen ? Dot::Old : Dot::Bad;
}
inline Dot powerDot(const StatusInputs& in) {
  if (!in.powerOn) return Dot::Off;
  if (in.power == PowerViewState::Reported) return Dot::Good;
  return in.power == PowerViewState::Stale ? Dot::Old : Dot::Bad;
}

inline Dot shellyDot(const StatusInputs& in) {
  if (in.shelly == ShellyView::Off) return Dot::Off;
  if (in.shelly == ShellyView::Reported) return Dot::Good;
  return in.shelly == ShellyView::Stale ? Dot::Old : Dot::Bad;
}

/** All dots in one number, two bits each, Wi-Fi in the lowest bits.
 *  Two equal numbers mean nothing to redraw. */
inline uint16_t statusDots(const StatusInputs& in) {
  if (!in.shown) return kStatusDotsHidden;
  const Dot dots[kStatusDotCount] = {in.wifi ? Dot::Good : Dot::Bad, alertDot(in),
                                     weatherDot(in), powerDot(in), shellyDot(in)};
  uint16_t packed = 0;
  for (unsigned i = 0; i < kStatusDotCount; i++) packed |= uint16_t(dots[i]) << (2 * i);
  return packed;
}
/** Dot number `index` (0..4) out of the number made by statusDots(). */
inline Dot statusDot(uint16_t packed, unsigned index) {
  return Dot((packed >> (2 * index)) & 3);
}
}  // namespace uspmini
