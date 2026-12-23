// Tries the helpers that read error reasons kept in flash or in RAM
// (textEmpty() and textStartsWith() in src/MiniFlashText.h, issue 115) on a
// computer. ARDUINO is set, so the helpers read through pgm_read_byte(), as
// on the panel (tests/host_include/pgmspace.h stands in for the real one).
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src -I tests/host_include
//       tests/test_flash_text.cpp -o /tmp/test_flash_text
//   /tmp/test_flash_text
#define ARDUINO 1
#include <cstdio>
#include "MiniFlashText.h"
#include "MiniPollPolicy.h"

using namespace uspmini;

static int failed = 0;

// Prints one check and counts it when it failed.
static void check(const char* name, bool ok) {
  std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
  if (!ok) failed++;
}

// textEmpty(): a missing text and "" are empty, any other text is not.
static void testEmpty() {
  check("missing text is empty", textEmpty(nullptr));
  check("\"\" is empty", textEmpty(""));
  check("one letter is not empty", !textEmpty("x"));
  check("flash text is not empty", !textEmpty(PSTR("HTTP status")));
}

// textStartsWith(): the whole prefix must match; a shorter text never does.
static void testStartsWith() {
  check("exact prefix", textStartsWith("TLS heap after trust", "TLS heap"));
  check("text equal to prefix", textStartsWith("TLS heap", "TLS heap"));
  check("shorter text", !textStartsWith("TLS", "TLS heap"));
  check("other text", !textStartsWith("HTTP status", "TLS heap"));
  check("empty text", !textStartsWith("", "TLS heap"));
  check("missing text", !textStartsWith(nullptr, "TLS heap"));
  check("empty prefix", textStartsWith("anything", ""));
}

// The alert retry rules read the reason through these helpers, so a reason
// kept in flash gives the same pause as one in RAM.
static void testAlertRetry() {
  AlertRetry retry;
  check("flash memory reason is a skip",
        skippedForMemory(PSTR("TLS heap before trust")));
  check("flash memory reason gives the quick retry",
        alertRetryDelay(0, PSTR("TLS heap after trust"), retry) == kQuickAlertRetryMs &&
            retry.skips == 1);
  check("good answer clears the skips",
        alertRetryDelay(200, "", retry) == retryDelay(200, true, true) && retry.skips == 0);
}

int main() {
  testEmpty();
  testStartsWith();
  testAlertRetry();
  std::printf("%s\n", failed ? "FAILED" : "all passed");
  return failed ? 1 : 0;
}
