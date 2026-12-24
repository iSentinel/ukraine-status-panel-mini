// A build without the New Year look (-D USP_MINI_NEW_YEAR=0): the clock
// screen stays as usual on every day of the holiday.
// Build: g++ -std=c++17 -I src tests/test_new_year_off.cpp
#define USP_MINI_NEW_YEAR 0
#include <cstdio>
#include "MiniNewYear.h"

int main() {
  tm eve{}, day{};
  eve.tm_mon = 11;
  eve.tm_mday = 31;
  day.tm_mday = 1;   // 1 January, 00:00
  const bool off = uspmini::newYearNow(eve, true, false) == uspmini::NewYear::Off &&
                   uspmini::newYearNow(day, true, false) == uspmini::NewYear::Off;
  std::puts(off ? "PASS: a build without the New Year look" : "FAILED: the look is on");
  return off ? 0 : 1;
}
