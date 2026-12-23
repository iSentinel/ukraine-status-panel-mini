// The days of the New Year look (src/MiniNewYear.h): on from 31 December
// 00:00 until 2 January 00:00 by the panel's local time, with the greeting
// screen in the first hour of the year and then in the first minute of
// every ten, and never with an alert or an unknown time. The moments are real UTC times turned into the time of the
// panel's zone, as the panel does it.
// Build: g++ -std=c++17 -I src tests/test_new_year.cpp
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <initializer_list>
#include "MiniNewYear.h"

using uspmini::NewYear;
using uspmini::newYearNow;
using uspmini::newYearSecondsLeft;

static const char kKyiv[] = "EET-2EEST,M3.5.0/3,M10.5.0/4";
static const char kWarsaw[] = "CET-1CEST,M3.5.0,M10.5.0/3";
static const time_t kNewYearKyiv = 1798754400;   // 1 January 2027, 00:00 in Kyiv
static const int kDay = 86400;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

/** The time `at` (UTC seconds) as the clock of a panel in `zone` shows it. */
static tm local(time_t at, const char* zone = kKyiv) {
  setenv("TZ", zone, 1);
  tzset();
  tm out{};
  localtime_r(&at, &out);
  return out;
}
/** The look at `offset` seconds from the New Year in Kyiv, no alert. */
static NewYear look(long offset, const char* zone = kKyiv) {
  return newYearNow(local(kNewYearKyiv + offset, zone), true, false);
}

int main() {
  check("30 December 23:59:59: off", look(-kDay - 1) == NewYear::Off);
  check("31 December 00:00:00: on", look(-kDay) == NewYear::Eve);
  check("31 December 23:59:59: still the eve", look(-1) == NewYear::Eve);
  check("1 January 00:00:00: greeting", look(0) == NewYear::Greeting);
  check("1 January 00:59:59: greeting for the whole hour", look(3599) == NewYear::Greeting);
  check("1 January 01:00:59: greeting", look(3659) == NewYear::Greeting);
  check("1 January 01:01:00: the day", look(3660) == NewYear::Day);
  check("1 January 12:09:59: the day", look(12 * 3600 + 599) == NewYear::Day);
  check("1 January 12:10:00: greeting again", look(12 * 3600 + 600) == NewYear::Greeting);
  check("1 January 12:11:00: the day", look(12 * 3600 + 660) == NewYear::Day);
  check("1 January 23:59:59: on", look(kDay - 1) == NewYear::Day);
  check("2 January 00:00:00: off", look(kDay) == NewYear::Off);
  check("31 January: off", look(30L * kDay) == NewYear::Off);
  check("1 February: off", look(31L * kDay) == NewYear::Off);
  check("a year later the same", look(365L * kDay) == NewYear::Greeting);
  check("a panel in Warsaw waits for its own midnight",
        look(0, kWarsaw) == NewYear::Eve && look(3600, kWarsaw) == NewYear::Greeting);

  check("countdown at the start of the day", newYearSecondsLeft(local(kNewYearKyiv - kDay)) == kDay);
  check("countdown in the last second", newYearSecondsLeft(local(kNewYearKyiv - 1)) == 1);

  for (long offset : {-1L, 0L, 60L}) {
    const tm now = local(kNewYearKyiv + offset);
    check("alert: off", newYearNow(now, true, true) == NewYear::Off);
    check("time not known: off", newYearNow(now, false, false) == NewYear::Off);
  }
  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
