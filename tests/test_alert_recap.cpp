// Tries the "all clear" note and the alerts-of-the-day counter
// (src/MiniAlertRecap.h) on a computer. Build and run from the repository
// folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_alert_recap.cpp -o /tmp/test_alert_recap
//   /tmp/test_alert_recap
#include <cstdio>
#include <cstring>
#include "MiniAlertRecap.h"

using namespace uspmini;

namespace {

// Prints one check and gives 1 when it failed.
int check(const char* name, bool ok) {
  std::printf("%-55s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

// True when formatLasted() writes `expected` for `seconds`.
bool lasted(uint32_t seconds, const char* expected) {
  char text[8];
  formatLasted(text, seconds);
  return std::strcmp(text, expected) == 0;
}

int testAllClear() {
  int failed = 0;
  failed += check("no note before any alert ended", !allClearShown(false, 0));
  failed += check("note right after the end", allClearShown(true, 0));
  failed += check("note in the tenth minute", allClearShown(true, kAllClearMs - 1));
  failed += check("no note after ten minutes", !allClearShown(true, kAllClearMs));
  return failed;
}

int testDay() {
  int failed = 0;
  AlertDay day;
  failed += check("a new panel has no alerts", day.count(100) == 0 && day.seconds(100) == 0);
  day.started(100);
  day.ended(100, 5040);
  day.started(100);
  day.ended(100, 600);
  failed += check("two alerts are counted", day.count(100) == 2);
  failed += check("their lengths are added", day.seconds(100) == 5640);
  failed += check("midnight hides yesterday", day.count(101) == 0 && day.seconds(101) == 0);
  day.started(101);
  failed += check("the next day starts from one", day.count(101) == 1 && day.seconds(101) == 0);
  return failed;
}

int testDayEdges() {
  int failed = 0;
  AlertDay day;
  day.started(-1);   // the clock is not set yet
  day.started(100);  // the clock is set: the same day goes on
  failed += check("an unknown date keeps the count", day.count(100) == 2);
  failed += check("an unknown date reads the count", day.count(-1) == 2);
  day.started(100);
  day.ended(101, 7200);  // began before midnight, ended after it
  failed += check("an alert across midnight ends in the new day",
                  day.count(101) == 0 && day.seconds(101) == 7200);
  AlertDay many;
  for (int i = 0; i < 300; ++i) many.started(5);
  many.ended(5, UINT32_MAX);
  many.ended(5, 10);
  failed += check("the counters do not overflow",
                  many.count(5) == 255 && many.seconds(5) == UINT32_MAX);
  return failed;
}

int testLasted() {
  int failed = 0;
  failed += check("less than a minute", lasted(59, "0:00"));
  failed += check("one hour 24 minutes", lasted(5040, "1:24"));
  failed += check("ten hours", lasted(36000, "10:00"));
  failed += check("very long alert", lasted(4000000, "99:59"));
  return failed;
}

}  // namespace

int main() {
  const int failed = testAllClear() + testDay() + testDayEdges() + testLasted();
  std::printf("%s\n", failed ? "FAILED" : "all passed");
  return failed ? 1 : 0;
}
