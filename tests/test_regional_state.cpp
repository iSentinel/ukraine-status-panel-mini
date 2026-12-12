// Tries when a region counts as "all clear" (src/MiniRegionalState.h) on a
// computer. Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_regional_state.cpp -o /tmp/test_regional_state
//   /tmp/test_regional_state
//
// The region must be missing from fetches that follow each other closely
// for a minute. A pause of over 65 s between them (offline, failing) or a
// list that conflicts with the one before starts the count again. Times are
// in milliseconds, also across the wrap of the 32-bit clock.
#include <cstdio>
#include "MiniRegionalState.h"

using uspmini::RegionalDisplay;
using uspmini::RegionalEvidence;
using uspmini::RegionalFrame;
using uspmini::RegionalState;

static int g_failed = 0;

static void check(const char* name, bool ok) {
  if (!ok) ++g_failed;
  std::printf("%-44s %s\n", name, ok ? "PASS" : "FAIL");
}

// A valid list: the region is missing (Unknown) or has an alert.
static RegionalFrame frame(uint32_t version, RegionalEvidence e) {
  RegionalFrame f;
  f.version = version;
  f.evidence = e;
  f.entries = 3;
  f.matched = e == RegionalEvidence::Unknown ? 0 : 1;
  return f;
}

// Missing from fetches every `step` ms from `start`, `count` times.
static uint32_t misses(RegionalState& s, uint32_t start, uint32_t step, int count) {
  uint32_t t = start;
  for (int i = 0; i < count; ++i, t += step) s.observe(14, frame(1, RegionalEvidence::Unknown), t);
  return t - step;
}

int main() {
  const auto clear = RegionalDisplay::Clear;
  RegionalState s(14);
  uint32_t t = misses(s, 1000, 10000, 7);   // 0..60 s, every 10 s
  check("missing for a minute: clear", s.state(t) == clear);

  RegionalState gap(14);
  gap.observe(14, frame(1, RegionalEvidence::Unknown), 1000);
  gap.observe(14, frame(1, RegionalEvidence::Unknown), 11000);
  t = misses(gap, 90000, 10000, 3);         // 79 s pause, then 20 s
  check("long pause: not clear yet", gap.state(t) != clear);
  t = misses(gap, t + 10000, 10000, 4);     // a full minute after the pause
  check("minute after the pause: clear", gap.state(t) == clear);
  t = misses(gap, t + 70000, 10000, 1);     // pause after the all-clear
  check("pause after clear: taken back", gap.state(t) != clear);

  RegionalState conflict(14);
  misses(conflict, 1000, 10000, 4);
  conflict.observe(14, frame(1, RegionalEvidence::Active), 41000);  // same version
  t = misses(conflict, 51000, 10000, 2);
  check("conflicting list: count again", conflict.state(t) != clear);

  RegionalState retry(14);
  t = misses(retry, 1000, 10000, 3);
  t = misses(retry, t + 45000, 10000, 3);   // one failed fetch, retried after 30 s
  check("one failed fetch: still counts", retry.state(t) == clear);

  RegionalState alert(14);
  alert.observe(14, frame(2, RegionalEvidence::Active), 1000);
  t = misses(alert, 11000, 10000, 4);
  check("alert then 30 s missing: not clear", alert.state(t) != clear);

  RegionalState wrap(14);
  t = misses(wrap, 0xFFFFFFFFu - 25000u, 10000, 7);  // crosses the wrap
  check("across the clock wrap: clear", wrap.state(t) == clear);
  std::printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
  return g_failed ? 1 : 0;
}
