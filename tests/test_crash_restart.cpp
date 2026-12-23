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

int main() {
  check("right after the crash the web page stays", !crashRestartDue(5000, 0));
  check("nobody came: restart after 3 minutes, not sooner",
        !crashRestartDue(kCrashIdleMs - 1, 0) && crashRestartDue(kCrashIdleMs, 0));
  check("a visitor after 2 minutes gets 3 more minutes",
        !crashRestartDue(kCrashIdleMs, 120000) && !crashRestartDue(299999, 120000) &&
        crashRestartDue(300000, 120000));
  check("a page opened again and again holds it for 15 minutes at most",
        !crashRestartDue(kCrashMaxMs - 1, kCrashMaxMs - 1000) &&
        crashRestartDue(kCrashMaxMs, kCrashMaxMs - 1000));
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
