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
  uint8_t off = 0;            // dots the owner took away: bit 0 is Wi-Fi, bit 4 Shelly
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
constexpr uint8_t kAllDots = (1u << kStatusDotCount) - 1;   // a bit for each dot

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

/** All dots in one number: two bits each, Wi-Fi in the lowest bits, and above
 *  them a bit for each dot the owner took away. Two equal numbers mean
 *  nothing to redraw. */
inline uint16_t statusDots(const StatusInputs& in) {
  const Dot dots[kStatusDotCount] = {in.wifi ? Dot::Good : Dot::Bad, alertDot(in),
                                     weatherDot(in), powerDot(in), shellyDot(in)};
  uint16_t packed = uint16_t(in.off & kAllDots) << (2 * kStatusDotCount);
  for (unsigned i = 0; i < kStatusDotCount; i++)
    if (!(in.off >> i & 1)) packed |= uint16_t(dots[i]) << (2 * i);
  return packed;
}
/** Dot number `index` (0..4) out of the number made by statusDots(). */
inline Dot statusDot(uint16_t packed, unsigned index) {
  return Dot((packed >> (2 * index)) & 3);
}
/** The dots the owner took away, out of the number made by statusDots(). */
inline uint8_t dotsOff(uint16_t packed) { return uint8_t(packed >> (2 * kStatusDotCount)); }

/** The dots to take away for a settings file of 0.6.1 or 0.6.2. There the
 *  owner chose screens without dots (`hidden`). When that was every screen
 *  shown (`screens`), no dot is wanted; a choice for only some of the
 *  screens has no match and is dropped. Both have a bit for each screen, by
 *  its number in uspmini::Page: 2 is the PC screen, 16 and 17 are the
 *  screens the owner built. */
inline uint8_t dotsOffFromScreens(uint32_t hidden, uint32_t screens) {
  return screens & ~hidden ? 0 : kAllDots;
}
}  // namespace uspmini
