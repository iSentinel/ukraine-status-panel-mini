#pragma once
// Care of an AMOLED screen: after some time without news the light may rest.
// Used for a long alert (MiniAlertLight.h), for a screen nobody has touched,
// and for the line "no alert" (MiniGlassMenuView.h).
//
// Pure rules, tried by tests/test_rest_timer.cpp.
#include <stdint.h>

namespace uspmini {
class RestTimer {
 public:
  static constexpr uint32_t kFadeMs = 30UL * 1000;   // the light goes down slowly

  /** @param afterMs so long there is no rest after the last news */
  explicit constexpr RestTimer(uint32_t afterMs) : after_(afterMs) {}

  /** Something new happened: no rest for a while. */
  void restart(uint32_t now) { since_ = now; rests_ = false; running_ = true; }
  /** Call it often. `news` starts the time again, and so does the first call. */
  void update(uint32_t now, bool news) {
    if (news || !running_) restart(now);
    if (uint32_t(now - since_) >= after_) rests_ = true;
  }
  /** Kept until the next news, also when millis() begins again. */
  bool rests() const { return rests_; }
  /** A light between `bright` and `calm`, which is the lower one. */
  uint8_t steps(uint32_t now, uint8_t bright, uint8_t calm) const {
    if (!rests_) return bright;
    const uint32_t faded = now - since_ - after_;
    return faded >= kFadeMs ? calm : uint8_t(bright - (bright - calm) * faded / kFadeMs);
  }

 private:
  uint32_t after_;
  uint32_t since_ = 0;
  bool rests_ = false, running_ = false;
};

/** The light of a screen that nobody has touched and that has not changed
 *  for long: a third less, but it can still be read. */
inline uint8_t idleLight(uint8_t usual) {
  constexpr uint8_t kReadable = 25;   // 10 %
  const uint8_t less = uint8_t(usual * 2 / 3);
  return usual <= kReadable ? usual : less < kReadable ? kReadable : less;
}
}  // namespace uspmini
