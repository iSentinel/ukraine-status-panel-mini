// Tries the record of valid alert answers (src/MiniAlertSuccess.h, review
// A02) on a computer. Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_alert_success.cpp -o /tmp/test_alert_success
//   /tmp/test_alert_success
#include <cstdio>
#include "MiniAlertSuccess.h"

using namespace uspmini;

static int failed = 0;

// Prints one check and counts it when it failed.
static void check(const char* what, bool ok) {
  std::printf("%-55s %s\n", what, ok ? "PASS" : "FAIL");
  if (!ok) failed++;
}

int main() {
  AlertSuccess s;
  check("nothing known before the first valid answer", !s.known && s.count == 0);
  s.note(10000);
  check("a valid answer is known and counted", s.known && s.count == 1);
  check("age grows while no valid answer comes", s.ageSec(75000) == 65);
  s.note(80000);
  check("the next valid answer starts the age again", s.ageSec(80999) == 0 && s.count == 2);
  s.forget();
  check("a new alert place forgets the time, keeps the count",
        !s.known && s.count == 2);
  AlertSuccess after;
  after.finish(1000, "");
  after.finish(20000, "invalid alert");
  after.finish(30000, "regional conflicting frame");
  after.finish(40000, "TLS heap before trust");
  after.finish(50000, "TLS connect failed");
  check("failed or broken answers leave the last valid time",
        after.count == 1 && after.ageSec(61000) == 60);
  after.finish(70000, "wifi or NTP");
  check("no Wi-Fi: age keeps growing from the last valid answer",
        after.count == 1 && after.ageSec(130000) == 129);
  after.finish(131000, "");
  check("recovery: the next valid answer starts the age again",
        after.count == 2 && after.ageSec(131500) == 0);
  AlertSuccess wrap;
  wrap.note(0xFFFFF000UL);
  check("the millis() counter wrapping around does not matter", wrap.ageSec(0x1000) == 8);
  AlertSuccess full;
  full.count = UINT32_MAX;
  full.note(1);
  check("the count stops at its largest value", full.count == UINT32_MAX);
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
