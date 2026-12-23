#pragma once
// New Year look of the clock screen (owner's request, 24.12.2026).
//
// It comes and goes by the panel's own clock, there is no setting for it:
//   31 December   garland, fir trees, snow and the time left until midnight
//   1 January     the same with a greeting; from 00:00 to 01:00, and then for
//                 one minute in every ten, a greeting screen with fireworks
//                 in place of any screen of the rotation
//   2 January     the usual look again, from 00:00
// The usual look also stays while an alert is on (the test alert too) and
// while the time is not known.
//
// A build with -D USP_MINI_NEW_YEAR=0 leaves this out (smaller firmware).
//
// The rule of the dates is plain code, checked by tests/test_new_year.cpp.
// The drawing is in MiniNewYear.cpp.
#include <stdint.h>
#include <time.h>
#include "MiniCities.h"             // Language
#include "MiniTimeHeaderLayout.h"   // TimeLayout

#ifndef USP_MINI_NEW_YEAR
#define USP_MINI_NEW_YEAR 1
#endif

namespace uspmini {
/** Which part of the New Year look is on. */
enum class NewYear : uint8_t { Off, Eve, Greeting, Day };
// On 1 January the greeting screen comes back for the first minute of
// every so many minutes.
constexpr int kGreetingEveryMin = 10;

/** The part for the panel's local time `now`. `valid`: the time is known.
 *  `alarm`: an alert or the test alert is on. */
inline NewYear newYearNow(const tm& now, bool valid, bool alarm) {
  if (!USP_MINI_NEW_YEAR || !valid || alarm) return NewYear::Off;
  if (now.tm_mon == 11 && now.tm_mday == 31) return NewYear::Eve;   // months count from 0
  if (now.tm_mon != 0 || now.tm_mday != 1) return NewYear::Off;
  const bool greeting = now.tm_hour == 0 || now.tm_min % kGreetingEveryMin == 0;
  return greeting ? NewYear::Greeting : NewYear::Day;
}

/** Seconds from the local time `now` of 31 December to midnight. */
inline int newYearSecondsLeft(const tm& now) {
  return 86400 - (now.tm_hour * 3600 + now.tm_min * 60 + now.tm_sec);
}

/** Draw the parts that stay as they are. `part` is not NewYear::Off, `at`
 *  is the layout of the clock screen, `bg` its background, already filled. */
void drawNewYear(Language lang, NewYear part, const tm& now, const TimeLayout& at, uint16_t bg);
/** Draw the parts that change every second: lights, countdown, fireworks. */
void drawNewYearSecond(Language lang, NewYear part, const tm& now, const TimeLayout& at,
                       uint16_t bg);
}  // namespace uspmini
