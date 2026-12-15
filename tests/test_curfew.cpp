// The curfew note: when it is shown and which end time it names.
// Build: g++ -std=c++17 -I src tests/test_curfew.cpp
#include <cstdio>
#include "MiniCurfew.h"

using uspmini::curfewEnd;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

int main() {
  const int midnight = 0, five = 5 * 60, eleven = 23 * 60;
  check("00:00-05:00 at 03:10: on until 05:00", curfewEnd(true, midnight, five, 190) == five);
  check("00:00-05:00 at 05:00: over", curfewEnd(true, midnight, five, five) == -1);
  check("23:00-05:00 at 23:30: on until 05:00", curfewEnd(true, eleven, five, 1410) == five);
  check("23:00-05:00 at 04:59: on until 05:00", curfewEnd(true, eleven, five, 299) == five);
  check("23:00-05:00 at 12:00: off", curfewEnd(true, eleven, five, 720) == -1);
  check("switched off: never shown", curfewEnd(false, midnight, five, 190) == -1);
  check("time unknown: not shown", curfewEnd(true, midnight, five, -1) == -1);
  check("same start and end: not shown", curfewEnd(true, five, five, five) == -1);
  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
