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
constexpr uint32_t kHeap = 30000;   // free memory of a panel that is well

// A good connection, and ordinary drops, are none of its business.
void testNothingToDo(uint32_t t) {
  DeadLinkRecovery recovery;
  for (uint32_t s = 0; s < 1000; s++)
    assert(recovery.step(t + s * kSecond, s % 100 < 50, false, kHeap) == Step::None);
}

// Dropped, joined again, back on the network: no restart, and a later dead
// connection gets its own full 3 minutes.
void testBackInTime(uint32_t t) {
  DeadLinkRecovery recovery;
  assert(recovery.step(t, true, true, kHeap) == Step::Rejoin);
  recovery.rejoined(true);
  assert(recovery.step(t + 100 * kSecond, false, false, kHeap) == Step::None);
  recovery.online(t + 110 * kSecond);
  assert(recovery.step(t + 200 * kSecond, true, false, kHeap) == Step::None);
  assert(recovery.step(t + 300 * kSecond, true, true, kHeap) == Step::Rejoin);
  recovery.rejoined(true);
  assert(recovery.step(t + 300 * kSecond + kLimit - 1, false, false, kHeap) == Step::None);
  assert(recovery.step(t + 300 * kSecond + kLimit, false, false, kHeap) == Step::Restart);
}

// The connection is found dead again every 30 seconds, never with an address
// in between: the 3 minutes still count from the first time.
void testRepeatedDeadLink(uint32_t t) {
  DeadLinkRecovery recovery;
  for (uint32_t s = 0; s < 180; s++) {
    const bool silent = s % 30 == 0;
    const Step expected = silent ? Step::Rejoin : Step::None;
    assert(recovery.step(t + s * kSecond, true, silent, kHeap) == expected);
    if (silent) recovery.rejoined(true);
  }
  assert(recovery.step(t + kLimit, true, true, kHeap) == Step::Restart);
}

// The library accepts the new join, but goes on saying "connected" and
// nothing happens any more.
void testStaleConnected(uint32_t t) {
  DeadLinkRecovery recovery;
  assert(recovery.step(t, true, true, kHeap) == Step::Rejoin);
  recovery.rejoined(true);
  for (uint32_t s = 1; s < 180; s++)
    assert(recovery.step(t + s * kSecond, true, false, kHeap) == Step::None);
  assert(recovery.step(t + kLimit, true, false, kHeap) == Step::Restart);
}

// The library refuses the new join: another try every 10 seconds, then the
// restart. One accepted try and an address end it.
void testRefusedJoin(uint32_t t) {
  DeadLinkRecovery refused;
  for (uint32_t s = 0; s < 180; s++) {
    const Step expected = s % 10 == 0 ? Step::Rejoin : Step::None;
    assert(refused.step(t + s * kSecond, true, s == 0, kHeap) == expected);
    if (expected == Step::Rejoin) refused.rejoined(false);
  }
  assert(refused.step(t + kLimit, true, false, kHeap) == Step::Restart);

  DeadLinkRecovery recovery;
  assert(recovery.step(t, true, true, kHeap) == Step::Rejoin);
  recovery.rejoined(false);
  // Dropped all the same: netLoop() joins again by itself.
  assert(recovery.step(t + 10 * kSecond, false, false, kHeap) == Step::None);
  assert(recovery.step(t + 11 * kSecond, true, false, kHeap) == Step::Rejoin);
  recovery.rejoined(true);
  recovery.online(t + 12 * kSecond);
  assert(recovery.step(t + kLimit + 60 * kSecond, true, false, kHeap) == Step::None);
}

// Off the network and the library fills the memory, as measured on an Ultra:
// a restart 2 seconds after it became low, well before it is used up.
void testMemoryRunsOut(uint32_t t) {
  DeadLinkRecovery recovery;
  uint32_t heap = kHeap;
  for (uint32_t s = 0;; s++, heap -= 700) {
    const Step step = recovery.step(t + s * kSecond, false, false, heap);
    if (step == Step::None) continue;
    assert(step == Step::Restart);
    break;
  }
  assert(heap < 16000 && heap > 12000);
}

// A short low moment does not count, nor does one on the network, where a
// download takes the memory.
void testShortLowMemory(uint32_t t) {
  DeadLinkRecovery recovery;
  for (uint32_t s = 0; s < 100; s++) {
    assert(recovery.step(t + s * kSecond, false, false, s % 3 ? 9000 : kHeap) == Step::None);
  }
  for (uint32_t s = 100; s < 200; s++)
    assert(recovery.step(t + s * kSecond, true, false, 5000) == Step::None);
  assert(recovery.step(t + 200 * kSecond, false, false, 15000) == Step::None);
  assert(recovery.step(t + 202 * kSecond, false, false, 15000) == Step::Restart);
}

// The panel gets its address and loses the network again between two calls of
// step(): the 2 seconds start again with the second loss.
void testLowMemoryInTwoLosses(uint32_t t) {
  DeadLinkRecovery recovery;
  assert(recovery.step(t, false, false, 15999) == Step::None);
  assert(recovery.step(t + 1600, false, false, 15999) == Step::None);
  recovery.online(t + 1700);
  assert(recovery.step(t + 2050, false, false, 15999) == Step::None);
  assert(recovery.step(t + 4049, false, false, 15999) == Step::None);
  assert(recovery.step(t + 4050, false, false, 15999) == Step::Restart);
}

}  // namespace

int main() {
  for (uint32_t start : {0u, 5000u, UINT32_MAX - 95 * kSecond, UINT32_MAX - 320 * kSecond}) {
    testNothingToDo(start);
    testBackInTime(start);
    testRepeatedDeadLink(start);
    testStaleConnected(start);
    testRefusedJoin(start);
    testMemoryRunsOut(start);
    testShortLowMemory(start);
    testLowMemoryInTwoLosses(start);
  }
  std::puts("PASS dead link recovery");
}
