#pragma once
// The last valid alert answer (review A02).
//
// How late alert checks start (alertLateMs, MiniPollPolicy.h) and how many
// started (MiniClient::alertChecks) do not tell whether any of them got a
// usable answer: a check can fail, time out or bring a broken answer every
// time. This record keeps when the last valid answer came and how many
// valid answers came since boot, for /api/status.
//
// Only an answer that was read and understood counts (finish()): a failed
// or broken answer never moves the time, so the age keeps growing until a
// valid one comes.
// Only plain C++ here, so the host test can check it
// (tests/test_alert_success.cpp).
#include <stdint.h>

namespace uspmini {

struct AlertSuccess {
  uint32_t at = 0;      // millis() when the last valid answer came
  uint32_t count = 0;   // valid answers since boot; stops at the largest value
  bool known = false;   // false: no valid answer for the current alert place

  // A valid answer came at `now` (millis()).
  void note(uint32_t now) {
    at = now;
    known = true;
    if (count != UINT32_MAX) ++count;
  }
  // After any alert request: `error` is what the request left ("" when the
  // answer was read and understood). Only such an answer counts; a failed
  // request, a broken or conflicting answer, or a check not sent for lack
  // of memory leaves the time of the last valid answer as it was.
  void finish(uint32_t now, const char* error) {
    if (!(error && error[0])) note(now);
  }
  // The alert place changed or alerts were switched on again: an answer
  // about the old place says nothing about the new one. The count stays.
  void forget() { known = false; }
  // Seconds since the last valid answer. Only meaningful while `known`;
  // the millis() counter may wrap around, so it is right for about 49 days.
  uint32_t ageSec(uint32_t now) const { return (now - at) / 1000; }
};

}  // namespace uspmini
