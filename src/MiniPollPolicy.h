#pragma once
#include <stdint.h>
#include <string.h>
#include "MiniAlertState.h"   // Alert: the state of the air alert
#include "MiniFlashText.h"   // textEmpty(), textStartsWith(): reasons may be in flash
namespace uspmini {
// Keep expired samples stale even after the 32-bit clock wraps again.
constexpr uint32_t kWeatherFreshMs = 2700000UL;
inline bool weatherSampleFresh(bool seen, bool& expired, uint32_t now, uint32_t good) {
  if (seen && uint32_t(now-good)>=kWeatherFreshMs) expired=true;
  return seen && !expired;
}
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
// `error` may be in flash (MiniFlashText.h).
inline bool skippedForMemory(const char* error) {
  return textStartsWith(error, "TLS heap");
}
// An alert answer counts as fresh for 30 s (AlertState::kFreshMs). The first
// try after a failed check therefore comes soon, so that one lost answer
// does not turn the screen to "state unknown". While the server stays
// silent the pause grows (5, 10, 20 s) up to the usual 30 s.
//
// The short pauses are for a server that works and loses an answer. They
// leave no room for the schedule, rates and the like, so a server that
// fails again and again must not get them each time: they come back only
// after kSteadyAnswers good answers in a row (about two minutes).
constexpr uint32_t kFirstAlertErrorMs = 5000UL;
constexpr uint8_t kShortAlertErrors = 3;
constexpr uint8_t kSteadyAnswers = 12;
/** What the pause before the next alert check depends on. */
struct AlertRetry {
  uint8_t skips = 0;   // checks in a row not sent for lack of memory
  uint8_t errors = 0;  // short pauses used since the answers were steady
  uint8_t good = 0;    // good answers in a row, up to kSteadyAnswers
};
/**
 * The pause before the next alert check, in milliseconds.
 *
 * @param status the HTTP code of the check that just ended.
 * @param error  its error, empty after a good answer.
 * @param retry  the outcomes of the last checks; updated here.
 */
inline uint32_t alertRetryDelay(int status, const char* error, AlertRetry& retry) {
  if (skippedForMemory(error)) {
    if (retry.skips >= kQuickAlertRetries) return retryDelay(status, true, false);
    ++retry.skips;
    return kQuickAlertRetryMs;
  }
  retry.skips = 0;
  const bool ok = textEmpty(error);
  const uint32_t usual = retryDelay(status, true, ok);
  if (!ok) retry.good = 0;
  else if (retry.good < kSteadyAnswers && ++retry.good == kSteadyAnswers) retry.errors = 0;
  // A refusal of the server (403, 429) keeps its long pause.
  if (ok || status == 403 || status == 429 || retry.errors >= kShortAlertErrors) return usual;
  return kFirstAlertErrorMs << retry.errors++;
}
/**
 * The pause before the next weather request, in milliseconds.
 *
 * A failed request stops the screen and the web page while it waits, so
 * the pause grows while the weather server stays silent: 1, 2 and then
 * 5 minutes. A request that was not sent for lack of memory costs no
 * waiting and is tried again a minute later, as before.
 *
 * @param status the HTTP code of the request that just ended.
 * @param error  its error, empty after a good answer.
 * @param errors failed requests in a row; updated here.
 */
inline uint32_t weatherRetryDelay(int status, const char* error, uint8_t& errors) {
  const bool ok = textEmpty(error);
  const uint32_t usual = retryDelay(status, false, ok);
  if (ok) errors = 0;
  if (ok || skippedForMemory(error)) return usual;
  if (errors < 3) ++errors;
  const uint32_t grown = errors == 1 ? 60000UL : errors == 2 ? 120000UL : 300000UL;
  return grown > usual ? grown : usual;   // 403 and 429: at least 2 minutes
}
/**
 * The pause before the next request of the weather or the crypto prices
 * while the panel saves energy (MiniSaving.h): twice as long after a good
 * answer. The data is still young enough then: weather is shown for 45
 * minutes, prices for 15. The pause after an error stays as it is.
 * Never used for alerts, their targets, the alert map or the schedule.
 */
constexpr uint32_t savingDelay(uint32_t usual, bool ok, bool saving) {
  return ok && saving ? 2 * usual : usual;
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
// The short pause after each download before the next one starts.
constexpr uint32_t kNetworkGapMs = 2000UL;
// The time a weather download usually takes (the TLS handshake included;
// 1.7 s was measured on the Ultra in #110). A weather download starts only
// when this much time is left before the next alert check (#110).
// This is a usual time, not an upper limit: a slow or failing weather
// server can make the alert check late. kPowerHandshakeMs and kPowerHttpMs
// (MiniPowerBudget.h) together are 10 s, but they are timeouts of separate
// steps, not a proven limit for the whole request; with a 10 s request the
// host test model gives 4 s of delay. No upper limit is used here: any
// limit above the 10 s between alert checks would keep the weather from
// starting while the alert checks succeed.
constexpr uint32_t kWeatherFitMs = 6000UL;
/**
 * True when an alert check should start now.
 *
 * @param enabled alert checks are switched on.
 * @param tried   at least one alert check has run since the start.
 * @param now     millis().
 * @param lastAt  millis() at the end of the last alert check.
 * @param delay   the pause planned after that check.
 */
inline bool alertCheckDue(bool enabled, bool tried, uint32_t now,
                          uint32_t lastAt, uint32_t delay) {
  return enabled && pauseOver(tried, now, lastAt, delay);
}
/**
 * True when a request that takes up to `needMs` ends before the next
 * check of a feed is due.
 *
 * @param now    millis().
 * @param lastAt millis() at the end of that feed's last check.
 * @param delay  the pause planned after that check.
 * @param needMs the longest time the request may take.
 */
inline bool fitsBeforeCheck(uint32_t now, uint32_t lastAt, uint32_t delay,
                            uint32_t needMs) {
  const uint32_t elapsed = now - lastAt;
  return elapsed < delay && delay - elapsed >= needMs;
}
/**
 * True when the short pause after the last download (kNetworkGapMs) still
 * holds the next request back. An alert check that is due does not wait
 * for this pause: alerts come first (#110).
 *
 * @param alertDue an alert check is due now (alertCheckDue()).
 * @param tried    a download has run since the start.
 * @param now      millis().
 * @param doneAt   millis() at the end of the last download.
 */
inline bool networkGapHolds(bool alertDue, bool tried, uint32_t now, uint32_t doneAt) {
  return !alertDue && !pauseOver(tried, now, doneAt, kNetworkGapMs);
}
// When the alert server stops answering, the optional sources wait this
// long, so the first tries to get the alert answer back have the panel to
// themselves. After that they run again: an alert server that is silent
// for hours must not stop the other data (#290).
constexpr uint32_t kAlertSilenceHoldMs = 120000UL;
/**
 * True when the optional sources (schedule, second weather place, rates
 * and the like) may be asked.
 *
 * They run without an alert and during an alert that is checked on time:
 * a long alert must not leave their data hours old. While the alert state
 * is unknown or old they wait, but only for kAlertSilenceHoldMs. Each
 * request still has to fit before the next alert check.
 *
 * @param state    the alert state now.
 * @param silentMs the time without a valid alert answer, in milliseconds.
 */
// Old data stays on the screen with its age. millis() starts again after
// 49.7 days, so the age is held at this largest value (24.8 days): the
// time of the data is moved along once the age gets there. Call it in
// every pass of the service loop with the time the data came.
constexpr uint32_t kDataAgeCapMs = 0x80000000UL;
inline uint32_t heldDataTime(uint32_t now, uint32_t at) {
  return uint32_t(now - at) >= kDataAgeCapMs ? now - kDataAgeCapMs : at;
}
inline bool backgroundAllowed(Alert state, uint32_t silentMs) {
  if (state==Alert::Clear || state==Alert::Active) return true;
  return silentMs >= kAlertSilenceHoldMs;
}
// Pick the first due bit at or above first, wrapping to the lowest bit.
// Only a granted turn advances the cursor. A zero cursor also starts at bit 0.
inline uint8_t nextBackground(uint8_t due,uint8_t& first) {
  if(!due)return 0;
  const uint8_t higher=due&~(first-1);
  const uint8_t candidates=higher?higher:due;
  const uint8_t selected=candidates&-candidates;
  first=uint8_t(selected<<1);
  return selected;
}

inline uint16_t nextRx(uint16_t current, bool recordTooLarge) {
  if (!recordTooLarge) return current;
  return current<=4096 ? 8192 : 16384;
}
// True when `value`, an age in whole seconds ("12"), is at most `maxAge`.
// `fraction`: "12.7" is an age too; the digits after the dot do not count.
inline bool ageAcceptable(const char* value, uint32_t maxAge, bool fraction=false) {
  if (!value || !*value) return false;
  uint32_t age=0;
  if (*value=='.') return false;
  for (; *value && *value!='.'; ++value) {
    if (*value<'0' || *value>'9') return false;
    if (age>maxAge/10) return false;
    age=age*10+uint32_t(*value-'0');
    if (age>maxAge) return false;
  }
  if (!*value) return true;
  if (!fraction || !*++value) return false;
  while (*value>='0' && *value<='9') ++value;
  return !*value;
}
}
