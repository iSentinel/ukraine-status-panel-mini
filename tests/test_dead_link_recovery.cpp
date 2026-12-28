// Host test for src/DeadLinkRecovery.h (issue 333): a dead connection is
// joined again, and the panel restarts when it is not back after 3 minutes.
// Every case also runs with a clock that starts again at 0 in the middle.
#include "../src/DeadLinkRecovery.h"

#include <cassert>
#include <cstdio>
#include <initializer_list>

using uspmini::DeadLinkRecovery;
using Step = uspmini::DeadLinkStep;

namespace {

constexpr uint32_t kSecond = 1000;
constexpr uint32_t kLimit = 180 * kSecond;

// A good connection, and ordinary drops, are none of its business.
void testNothingToDo(uint32_t t) {
  DeadLinkRecovery recovery;
  for (uint32_t s = 0; s < 1000; s++)
    assert(recovery.step(t + s * kSecond, s % 100 < 50, false) == Step::None);
}

// Dropped, joined again, back on the network: no restart, and a later dead
// connection gets its own full 3 minutes.
void testBackInTime(uint32_t t) {
  DeadLinkRecovery recovery;
  assert(recovery.step(t, true, true) == Step::Rejoin);
  recovery.rejoined(true);
  assert(recovery.step(t + 100 * kSecond, false, false) == Step::None);
  recovery.online(t + 110 * kSecond);
  assert(recovery.step(t + 200 * kSecond, true, false) == Step::None);
  assert(recovery.step(t + 300 * kSecond, true, true) == Step::Rejoin);
  recovery.rejoined(true);
  assert(recovery.step(t + 300 * kSecond + kLimit - 1, false, false) == Step::None);
  assert(recovery.step(t + 300 * kSecond + kLimit, false, false) == Step::Restart);
}

// The connection is found dead again every 30 seconds, never with an address
// in between: the 3 minutes still count from the first time.
void testRepeatedDeadLink(uint32_t t) {
  DeadLinkRecovery recovery;
  for (uint32_t s = 0; s < 180; s++) {
    const bool silent = s % 30 == 0;
    assert(recovery.step(t + s * kSecond, true, silent) == (silent ? Step::Rejoin : Step::None));
    if (silent) recovery.rejoined(true);
  }
  assert(recovery.step(t + kLimit, true, true) == Step::Restart);
}

// The library accepts the new join, but goes on saying "connected" and
// nothing happens any more.
void testStaleConnected(uint32_t t) {
  DeadLinkRecovery recovery;
  assert(recovery.step(t, true, true) == Step::Rejoin);
  recovery.rejoined(true);
  for (uint32_t s = 1; s < 180; s++)
    assert(recovery.step(t + s * kSecond, true, false) == Step::None);
  assert(recovery.step(t + kLimit, true, false) == Step::Restart);
}

// The library refuses the new join: another try every 10 seconds, then the
// restart. One accepted try and an address end it.
void testRefusedJoin(uint32_t t) {
  DeadLinkRecovery refused;
  for (uint32_t s = 0; s < 180; s++) {
    const Step expected = s % 10 == 0 ? Step::Rejoin : Step::None;
    assert(refused.step(t + s * kSecond, true, s == 0) == expected);
    if (expected == Step::Rejoin) refused.rejoined(false);
  }
  assert(refused.step(t + kLimit, true, false) == Step::Restart);

  DeadLinkRecovery recovery;
  assert(recovery.step(t, true, true) == Step::Rejoin);
  recovery.rejoined(false);
  // Dropped all the same: netLoop() joins again by itself.
  assert(recovery.step(t + 10 * kSecond, false, false) == Step::None);
  assert(recovery.step(t + 11 * kSecond, true, false) == Step::Rejoin);
  recovery.rejoined(true);
  recovery.online(t + 12 * kSecond);
  assert(recovery.step(t + kLimit + 60 * kSecond, true, false) == Step::None);
}

}  // namespace

int main() {
  for (uint32_t start : {0u, 5000u, UINT32_MAX - 95 * kSecond, UINT32_MAX - 320 * kSecond}) {
    testNothingToDo(start);
    testBackInTime(start);
    testRepeatedDeadLink(start);
    testStaleConnected(start);
    testRefusedJoin(start);
  }
  std::puts("PASS dead link recovery");
}
