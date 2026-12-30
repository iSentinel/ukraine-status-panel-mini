// When the connection to AIDA64 may open again after it made way for an
// alert check (src/MiniAida64Yield.h, issue 307).
// Build: g++ -std=c++17 -I src tests/test_aida64_yield.cpp
#include <cassert>
#include <cstdio>
#include "MiniAida64Yield.h"

using uspmini::Aida64Yield;

constexpr uint32_t kNeed = 28000;

static void firstOpenIsFree() {
  Aida64Yield rule;
  assert(rule.mayOpen(0, 0, 12000, kNeed));   // no check was skipped for it
}

static void waitsForGoodChecksAndRoom() {
  Aida64Yield rule;
  rule.yielded(1000);
  assert(!rule.mayOpen(11000, 1, 40000, kNeed));       // one good check is too early
  assert(!rule.mayOpen(61000, 6, kNeed - 1, kNeed));   // no room for both
  assert(rule.mayOpen(61000, 6, kNeed, kNeed));
  assert(!rule.mayOpen(62000, 0, 0, kNeed));           // asking alone changes nothing
  rule.opened();
  assert(rule.mayOpen(62000, 0, 0, kNeed));            // open until it yields again
}

static void longPauseAlsoOverTheWrap() {
  Aida64Yield rule;
  const uint32_t at = UINT32_MAX - 1000;
  rule.yielded(at);
  assert(!rule.mayOpen(at + Aida64Yield::kLongPauseMs - 1, 200, 0, kNeed));
  assert(rule.mayOpen(at + Aida64Yield::kLongPauseMs, 0, 0, kNeed));
}

// An hour of a panel that has room for an alert check only without the
// connection: checks every 10 s, the connection asks in between.
static void skipsInAnHour() {
  Aida64Yield rule;
  bool open = false;
  uint8_t good = 0;
  int skipped = 0;
  for (uint32_t now = 0; now < 3600000; now += 10000) {
    open = open || rule.mayOpen(now, good, open ? 26900 : 27200, kNeed);
    if (open) {            // the check finds too little memory
      ++skipped;
      good = 0;
      rule.yielded(now);
      open = false;
    } else if (good < 255) {
      ++good;
    }
  }
  assert(skipped <= 6);    // every second one, 180, without the rule
}

int main() {
  firstOpenIsFree();
  waitsForGoodChecksAndRoom();
  longPauseAlsoOverTheWrap();
  skipsInAnHour();
  std::puts("AIDA64 makes way for alerts: PASS");
}
