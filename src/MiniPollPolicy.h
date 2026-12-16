#pragma once
#include <stdint.h>
#include <string.h>
namespace uspmini {
inline uint32_t retryDelay(int status, bool alert, bool ok) {
  if (status==403 || status==429) return 120000UL;
  if (alert) return ok ? 10000UL : 30000UL;
  return ok ? 900000UL : 60000UL;
}
// A block of memory that could not be taken (the second weather place) is
// asked for again at most once in kAllocRetryMs, not on every pass of the
// main loop.
constexpr uint32_t kAllocRetryMs = 60000UL;
// The second weather place is asked for at most once in kWeather2GapMs,
// also when its screen was switched off and on again or the place was
// changed in between (each of these starts with an empty state).
constexpr uint32_t kWeather2GapMs = 60000UL;
/**
 * True when a pause after an earlier event is over.
 *
 * @param happened the event happened at all; without it there is no pause.
 * @param now      millis().
 * @param at       millis() of that event.
 * @param pause    the length of the pause in milliseconds.
 */
inline bool pauseOver(bool happened, uint32_t now, uint32_t at, uint32_t pause) {
  return !happened || uint32_t(now - at) >= pause;
}
/**
 * True when memory may be asked for (again).
 *
 * @param failed the last try failed.
 * @param now    millis().
 * @param at     millis() of that failed try.
 */
inline bool allocRetryDue(bool failed, uint32_t now, uint32_t at) {
  return pauseOver(failed, now, at, kAllocRetryMs);
}
// An alert check that could not start because free memory was short for a
// moment (for example while the web page was being sent) is tried again
// soon: the first kQuickAlertRetries times after kQuickAlertRetryMs, then
// after the usual pause for an error.
constexpr uint8_t kQuickAlertRetries = 5;
constexpr uint32_t kQuickAlertRetryMs = 3000UL;
// True when `error` says that the request was not sent for lack of memory
// (the two "TLS heap ..." reasons of the memory check before a request).
inline bool skippedForMemory(const char* error) {
  return error && strncmp(error, "TLS heap", 8) == 0;
}
// The pause before the next alert check. `skips` counts the checks in a row
// that were not sent for lack of memory; any other outcome clears it.
inline uint32_t alertRetryDelay(int status, const char* error, uint8_t& skips) {
  if (!skippedForMemory(error)) {
    skips = 0;
    return retryDelay(status, true, !(error && error[0]));
  }
  if (skips >= kQuickAlertRetries) return retryDelay(status, true, false);
  ++skips;
  return kQuickAlertRetryMs;
}
// How much later than planned an alert check starts. `lastAt` is when the
// last check ended and `delay` the pause planned after it. Other requests,
// the web page and a lost Wi-Fi connection all make a check late; 0 when it
// starts on time. The millis() counter may wrap around: the subtraction
// of unsigned numbers still gives the right time.
inline uint32_t alertLateMs(uint32_t now, uint32_t lastAt, uint32_t delay) {
  const uint32_t waited = now - lastAt;
  return waited > delay ? waited - delay : 0;
}
inline uint16_t nextRx(uint16_t current, bool recordTooLarge) {
  if (!recordTooLarge) return current;
  return current<=4096 ? 8192 : 16384;
}
inline bool ageAcceptable(const char* value, uint32_t maxAge) {
  if (!value || !*value) return false;
  uint32_t age=0;
  for (; *value; ++value) {
    if (*value<'0' || *value>'9') return false;
    if (age>maxAge/10) return false;
    age=age*10+uint32_t(*value-'0');
    if (age>maxAge) return false;
  }
  return true;
}
}
