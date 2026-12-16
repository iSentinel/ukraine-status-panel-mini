// Pauses between requests (src/MiniPollPolicy.h).
// Build: g++ -std=c++17 -I src tests/test_poll_policy.cpp
#include <cstdio>
#include "MiniPollPolicy.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

static void testUsualPauses() {
  check("alert: 10 s after a good answer, 30 s after an error",
        retryDelay(200, true, true) == 10000UL && retryDelay(-1, true, false) == 30000UL);
  check("a refusal of the server (403, 429): 2 minutes",
        retryDelay(403, true, false) == 120000UL && retryDelay(429, false, false) == 120000UL);
  check("other data: 15 minutes, or 1 minute after an error",
        retryDelay(200, false, true) == 900000UL && retryDelay(500, false, false) == 60000UL);
}

static void testMemorySkips() {
  check("the two memory reasons are known, other errors are not",
        skippedForMemory("TLS heap before trust") && skippedForMemory("TLS heap after trust") &&
        !skippedForMemory("") && !skippedForMemory("TLS connect failed") &&
        !skippedForMemory(nullptr));
  uint8_t skips = 0;
  bool quick = true;
  for (int i = 0; i < kQuickAlertRetries; i++)
    quick = quick && alertRetryDelay(0, "TLS heap after trust", skips) == kQuickAlertRetryMs;
  check("a check skipped for memory is tried again soon", quick);
  check("after several skips in a row the usual error pause is back",
        alertRetryDelay(0, "TLS heap after trust", skips) == 30000UL &&
        alertRetryDelay(0, "TLS heap before trust", skips) == 30000UL);
  check("a good answer gives the usual pause and clears the count",
        alertRetryDelay(200, "", skips) == 10000UL && skips == 0);
  check("the next skip is tried again soon once more",
        alertRetryDelay(0, "TLS heap before trust", skips) == kQuickAlertRetryMs && skips == 1);
  check("another error clears the count too",
        alertRetryDelay(-1, "TLS connect failed", skips) == 30000UL && skips == 0);
  skips = 2;
  check("a refusal of the server keeps its 2 minutes",
        alertRetryDelay(429, "HTTP status", skips) == 120000UL && skips == 0);
}

static void testAlertLate() {
  check("a check on time or early is not late",
        alertLateMs(20000, 10000, 10000) == 0 && alertLateMs(15000, 10000, 10000) == 0);
  check("a check held by a 9 s request is 9 s late",
        alertLateMs(29000, 10000, 10000) == 9000);
  check("the millis() counter wrapping around does not matter",
        alertLateMs(4000, 0xFFFFF000UL, 3000) == 5096);
}

static void testAllocRetry() {
  check("the first try for memory is made at once", allocRetryDue(false, 5, 0));
  check("after a failed try nothing is asked for a minute",
        !allocRetryDue(true, 1000, 1000) && !allocRetryDue(true, 60999, 1000));
  check("a minute later memory is asked for again", allocRetryDue(true, 61000, 1000));
  check("the millis() counter wrapping around does not matter",
        !allocRetryDue(true, 100, 0xFFFFFF00UL) && allocRetryDue(true, 60000, 0xFFFFFF00UL));
}

// Found on a panel: switching the screen of the second place off and on
// 50 times started 49 forecast requests, one per switch.
static void testWeather2Gap() {
  check("the first request for the second place is not held back",
        pauseOver(false, 5, 0, kWeather2GapMs));
  check("switching the screen on again 12 s after a request starts no new one",
        !pauseOver(true, 13000, 1000, kWeather2GapMs));
  check("no new request just before a minute is over",
        !pauseOver(true, 60999, 1000, kWeather2GapMs));
  check("a minute after the last request the next one may start",
        pauseOver(true, 61000, 1000, kWeather2GapMs));
  check("the gap survives the millis() counter wrapping around",
        !pauseOver(true, 100, 0xFFFFFF00UL, kWeather2GapMs) &&
        pauseOver(true, 60000, 0xFFFFFF00UL, kWeather2GapMs));
}

int main() {
  testAllocRetry();
  testWeather2Gap();
  testUsualPauses();
  testMemorySkips();
  testAlertLate();
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
