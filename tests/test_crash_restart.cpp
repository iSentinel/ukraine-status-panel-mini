// The restart after a crash (src/CrashRestart.h).
// Build: g++ -std=c++17 -I src tests/test_crash_restart.cpp
#include <cstdio>
#include "CrashRestart.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

static void testTimes() {
  const uint32_t ready = 70000;   // a slow Wi-Fi join: the page works after 70 s
  check("the 3 minutes start when the page can be reached, not at power-on",
        !crashRestartDue(kCrashIdleMs, ready, 0) &&
        !crashRestartDue(ready + kCrashIdleMs - 1, ready, 0) &&
        crashRestartDue(ready + kCrashIdleMs, ready, 0));
  check("a visitor after 2 minutes gets 3 more minutes",
        !crashRestartDue(ready + 299999, ready, ready + 120000) &&
        crashRestartDue(ready + 300000, ready, ready + 120000));
  const uint32_t cap = ready + kCrashMaxMs;
  check("a page used again and again holds it for 15 minutes at most",
        !crashRestartDue(cap - 1, ready, cap - 1000) && crashRestartDue(cap, ready, cap - 1000));
  check("a hotspot used before the page was ready does not shorten the time",
        !crashRestartDue(ready + 1000, ready, 5));
}

// A model of main.cpp over many starts: which mode a start gets and what
// becomes of the counter of quick restarts (Platform.h). The panel crashes
// `crashAfterMs` after every normal start.
struct Run {
  int normal = 0, afterCrash = 0, rescue = 0;
};
static Run repeatedCrash(uint32_t crashAfterMs, int starts) {
  const uint32_t stableMs = 30000;   // kStableMs in main.cpp
  const uint8_t rescueBoots = 3;     // kRescueBoots in main.cpp
  Run run;
  uint8_t quick = 0;
  bool crashed = false, first = true;
  for (int i = 0; i < starts; i++) {
    quick = first ? 0 : quick + 1;   // power-on does not count, own restarts do
    first = false;
    uint32_t upMs = crashAfterMs;
    if (quick >= rescueBoots) {
      ++run.rescue;
      upMs = 600000;                 // kRescueIdleMs
      crashed = false;
    } else if (crashed) {
      ++run.afterCrash;
      for (upMs = 0; !crashRestartDue(upMs, 0, 0);) upMs += 1000;
      crashed = false;
    } else {
      ++run.normal;
      crashed = true;
    }
    if (upMs >= stableMs || !crashed) quick = 0;   // stable, or a planned restart
  }
  return run;
}

static void testRepeatedCrash() {
  const Run quick = repeatedCrash(5000, 100), slow = repeatedCrash(3600000, 100);
  check("a crash at every start: normal starts and the web page take turns",
        quick.normal == 50 && quick.afterCrash == 50 && quick.rescue == 0);
  check("a crash after an hour gives the same turns",
        slow.normal == 50 && slow.afterCrash == 50 && slow.rescue == 0);
}

int main() {
  testTimes();
  testRepeatedCrash();
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
