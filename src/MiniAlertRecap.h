#pragma once
// What the panel remembers about alerts that are over: how long the last
// one was and how many there were today. Shown in the footer for ten
// minutes after an alert ends ("all clear") and on the status page.
//
// The numbers are what this panel saw since it was switched on. They are
// not official: an alert that began before the panel started is counted
// from the start of the panel.
#include <stdint.h>
#include "MiniFlashText.h"   // USP_SNPRINTF()

namespace uspmini {
// How long the "all clear" note stays in the footer after an alert ends.
constexpr uint32_t kAllClearMs = 10UL * 60UL * 1000UL;

/** True while the "all clear" note is shown: `sinceEndMs` after the end. */
inline bool allClearShown(bool ended, uint32_t sinceEndMs) {
  return ended && sinceEndMs < kAllClearMs;
}

/**
 * Alerts of the current day: their number and their total length.
 *
 * `date` is any number that changes at midnight (the caller uses the day
 * number of the panel clock). A negative date means "time not known": the
 * counters are then kept as they are.
 */
class AlertDay {
 public:
  /** An alert began on day `date`. */
  void started(int date) {
    roll(date);
    if (count_ < UINT8_MAX) ++count_;
  }

  /** An alert that lasted `seconds` ended on day `date`. */
  void ended(int date, uint32_t seconds) {
    roll(date);
    seconds_ = seconds > UINT32_MAX - seconds_ ? UINT32_MAX : seconds_ + seconds;
  }

  /** Number of alerts on day `date` (0 after midnight until the next one). */
  uint8_t count(int date) const { return sameDay(date) ? count_ : 0; }

  /** Total length, in seconds, of the alerts that ended on day `date`. */
  uint32_t seconds(int date) const { return sameDay(date) ? seconds_ : 0; }

 private:
  bool sameDay(int date) const { return date < 0 || date_ < 0 || date == date_; }

  // Start a new day: forget yesterday's alerts.
  void roll(int date) {
    if (!sameDay(date)) {
      count_ = 0;
      seconds_ = 0;
    }
    if (date >= 0) date_ = date;
  }

  int date_ = -1;
  uint32_t seconds_ = 0;
  uint8_t count_ = 0;
};

/** Write a length as hours and minutes, "1:24" (at most "99:59"). */
inline void formatLasted(char (&out)[8], uint32_t seconds) {
  const uint32_t whole = seconds / 60;
  const uint32_t minutes = whole < 5999 ? whole : 5999;   // 5999 minutes are "99:59"
  USP_SNPRINTF(out, sizeof(out), "%u:%02u", unsigned(minutes / 60), unsigned(minutes % 60));
}
}  // namespace uspmini
