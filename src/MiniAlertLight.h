#pragma once
// How bright the AMOLED is during an alert (build flag USP_SQUARE_SCREEN).
// Its points wear out when they shine brightly for hours, always the same
// ones. So an alert is bright only while it is news: for five minutes after
// it began, after a new kind of threat and after a touch. Then the light goes
// down slowly, but the alert can be read all the time.
//
// Pure rules, tried by tests/test_alert_light.cpp. Light is in steps, 0..255.
#include <stdint.h>
#include "MiniRestTimer.h"

namespace uspmini {
class AlertLight {
 public:
  static constexpr uint32_t kBrightMs = 5UL * 60 * 1000;
  static constexpr uint8_t kMost = 89;    // 35 %: a long alert is not brighter
  static constexpr uint8_t kLeast = 25;   // 10 %: and not darker, also at night

  /** What the panel knows now. `threats` has a bit for each kind. */
  void update(uint32_t now, bool alert, uint8_t threats) {
    if (alert) news_.update(now, !alert_ || (threats & ~threats_));
    alert_ = alert;
    threats_ = alert ? threats : 0;
  }
  /** Full light again, for example after a touch. */
  void brighten(uint32_t now) { news_.restart(now); }
  /** True when the alert is no longer news: its screen has fewer bright points. */
  bool rests() const { return alert_ && news_.rests(); }

  /** The light of the screen during the alert.
   *  @param bright the light of an alert that is news
   *  @param usual the light of this hour without an alert */
  uint8_t steps(uint32_t now, uint8_t bright, uint8_t usual) const {
    if (!rests()) return bright;
    const uint8_t calm = usual > kMost ? kMost : readable(usual);
    return news_.steps(now, bright, calm < bright ? calm : bright);
  }
  /** `usual`, or the least light that can be read. */
  static uint8_t readable(uint8_t usual) { return usual < kLeast ? kLeast : usual; }

 private:
  RestTimer news_{kBrightMs};
  uint8_t threats_ = 0;
  bool alert_ = false;
};
}  // namespace uspmini
