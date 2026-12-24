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
#include "MiniFlashText.h"   // textEmpty(): the reason may be in flash

namespace uspmini {

// The shown age stops at 2^31 ms (about 24.8 days), long before the
// millis() counter wraps around (about 49.7 days): a long outage must never
// look like a fresh answer.
constexpr uint32_t kAlertAgeCapMs = 0x80000000UL;

struct AlertSuccess {
  uint32_t at = 0;      // millis() when the last valid answer came
  uint32_t count = 0;   // valid answers since boot; stops at the largest value
  bool known = false;   // false: no valid answer for the current alert place
  bool capped = false;  // the age reached kAlertAgeCapMs and stays there

  // A valid answer came at `now` (millis()).
  void note(uint32_t now) {
    at = now;
    known = true;
    capped = false;
    if (count != UINT32_MAX) ++count;
  }
  // After any alert request: `error` is what the request left ("" when the
  // answer was read and understood). Only such an answer counts; a failed
  // request, a broken or conflicting answer, or a check not sent for lack
  // of memory leaves the time of the last valid answer as it was.
  // `error` may be in flash (MiniFlashText.h).
  void finish(uint32_t now, const char* error) {
    if (textEmpty(error)) note(now);
  }
  // The alert place changed or alerts were switched on again: an answer
  // about the old place says nothing about the new one. The count stays.
  void forget() {
    known = false;
    capped = false;
  }
  // Called regularly (each pass of the service loop): fixes the age at its
  // largest value once it gets there, so the counter wrapping around later
  // cannot make it small again.
  void tick(uint32_t now) {
    if ((known ? now - at : now) >= kAlertAgeCapMs) capped = true;
  }
  // Milliseconds without a valid answer, at most kAlertAgeCapMs: since
  // the last one, or since the start of the panel when none came yet
  // (millis() starts at 0). tick() keeps a very long silence long when
  // the counter wraps around.
  uint32_t silentMs(uint32_t now) const {
    const uint32_t ms = known ? now - at : now;
    return capped || ms >= kAlertAgeCapMs ? kAlertAgeCapMs : ms;
  }
  // Seconds since the last valid answer, at most kAlertAgeCapMs / 1000.
  // Only meaningful while `known`.
  uint32_t ageSec(uint32_t now) const {
    const uint32_t ms = now - at;
    return capped || ms >= kAlertAgeCapMs ? kAlertAgeCapMs / 1000 : ms / 1000;
  }
};

}  // namespace uspmini
