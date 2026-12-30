// Host test of when the panel connects to AIDA64 on the PC (#483).
// tests/test_aida64_service.py builds it together with the real
// src/MiniAida64.cpp; panel.h stands in for the rest of the panel.
#include <cassert>
#include <cstdio>
#include <functional>

#include "MiniAida64.h"
#include "panel.h"

void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
  ++panel.allocations;
  return panel.noMemory ? nullptr : std::malloc(size);
}

namespace {
using uspmini::Aida64Connect;
using Times = std::vector<uint32_t>;

const IPAddress kPc{0x0201A8C0}, kOtherPc{0x0301A8C0};
constexpr uint16_t kPort = 80;
const char kReading[] =
    "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n\r\n"
    "data: X|CPU_LOAD 42%{|}\n\n";
uint32_t start = 0;   // where millis() stands when a case begins

/** A new case: the screen was off, so nothing is remembered. */
void begin() {
  panel = Panel();
  panel.now = start;
  uspmini::aida64Service(false, kPc, kPort);
}

/** Run the main loop for `ms`, `change` sets what the panel meets. */
void run(uint32_t ms, const std::function<void(uint32_t)>& change = {},
         const IPAddress& pc = kPc) {
  for (const uint32_t end = panel.now + ms; panel.now != end; panel.now += 10) {
    if (change) change(panel.now - start);
    uspmini::aida64Service(true, pc, kPort);
  }
}

/** The times of the connections since the case began. */
Times opens() {
  Times out;
  for (uint32_t at : panel.opens) out.push_back(at - start);
  return out;
}

const Times kUsual = {0, 5000, 15000, 35000};

/** True in the third second of every ten. */
bool pulse(uint32_t t) { return t % 10000 >= 2000 && t % 10000 < 3000; }

// The PC is off. A short interruption does not shorten the wait.
void testInterruptionsKeepTheWait() {
  begin();
  run(60000);
  assert(opens() == kUsual);
  begin();
  run(60000, [](uint32_t t) { panel.wifi = !pulse(t); });
  assert(opens() == kUsual);
  begin();
  run(60000, [](uint32_t t) { panel.heap = pulse(t) ? 9000 : 30000; });
  assert(opens() == kUsual);
  begin();
  run(60000, [](uint32_t t) { panel.largeBody = pulse(t); });
  assert(opens() == kUsual);
}

// A wait that ended during the interruption is not made longer.
void testOpensAfterALongInterruption() {
  begin();
  run(60000, [](uint32_t t) { panel.wifi = t < 1000 || t >= 9000; });
  assert(opens() == (Times{0, 9000, 19000, 39000}));
}

// The memory is free meanwhile, and the page still shows the wait.
void testNothingKeptWhileWaiting() {
  begin();
  run(2000);
  const uint32_t before = panel.allocations;
  panel.wifi = false;
  run(100);
  panel.wifi = true;
  run(2000);
  assert(panel.allocations == before);
  const uspmini::Aida64Diagnostics shown = uspmini::aida64Diagnostics();
  assert(shown.problem == uspmini::Aida64Problem::Connect);
  assert(shown.retryInMs == 900 && !shown.connected);
}

// Another PC, or the screen switched off and on: tried at once.
void testNewSettingsStartAgain() {
  begin();
  run(1000);
  run(1000, {}, kOtherPc);
  assert(opens() == (Times{0, 1000}));
  uspmini::aida64Service(false, kOtherPc, kPort);
  run(1000, {}, kOtherPc);
  assert(opens() == (Times{0, 1000, 2000}));
}

// Readings came: after an interruption the panel connects at once.
void testGoodConnectionComesBackAtOnce() {
  begin();
  run(6000, [](uint32_t t) {
    panel.answer = t < 5000 ? Aida64Connect::Failed : Aida64Connect::Ready;
    panel.data = kReading;
  });
  assert(uspmini::aida64Diagnostics().connected);
  panel.wifi = false;
  run(1000);
  panel.wifi = true;
  run(1000);
  assert(opens() == (Times{0, 5000, 7000}));
}

// No memory for the connection: asked again after the wait, not every pass.
void testNoMemoryWaits() {
  begin();
  panel.noMemory = true;
  const uint32_t before = panel.allocations;
  run(12000);
  assert(panel.allocations - before == 3 && opens().empty());
}

// After it made way for an alert check, the connection may come back early
// once. That is used up only when it really opens.
void testEarlyReturnIsUsedOnlyWhenOpened() {
  begin();
  panel.answer = Aida64Connect::Ready;
  panel.data = kReading;
  run(1000);
  panel.starved = true;
  run(100);
  panel.starved = false;
  panel.goodChecks = 6;
  panel.heap = 70000;
  panel.windowOpen = false;   // room for it, but an alert check is near
  run(1000);
  panel.windowOpen = true;    // now there is time, but no room any more
  panel.goodChecks = 0;
  panel.heap = 23000;
  run(1000);
  assert(opens() == (Times{0}));
  panel.goodChecks = 6;
  panel.heap = 70000;
  run(1000);
  assert(opens() == (Times{0, 3100}));
}

void runAll() {
  testInterruptionsKeepTheWait();
  testOpensAfterALongInterruption();
  testNothingKeptWhileWaiting();
  testNewSettingsStartAgain();
  testGoodConnectionComesBackAtOnce();
  testNoMemoryWaits();
  testEarlyReturnIsUsedOnlyWhenOpened();
}
}  // namespace

int main() {
  start = 1000000;
  runAll();
  start = UINT32_MAX - 6000;   // millis() starts again from 0 meanwhile
  runAll();
  std::puts("PASS: the wait before the next connection to AIDA64 is kept");
}
