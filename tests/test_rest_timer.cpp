// Care of an AMOLED: when the light may rest, and how it goes down.
#include "../src/MiniRestTimer.h"
#include <cassert>
#include <cstdio>

using namespace uspmini;

int main() {
  constexpr uint32_t kStart = 0xFFFFF000u, kAfter = 60000;   // the time starts again soon
  RestTimer timer(kAfter);
  timer.update(kStart, false);   // the first look begins the time
  assert(!timer.rests());
  timer.update(kStart + kAfter - 1, false);
  assert(!timer.rests() && timer.steps(kStart + kAfter - 1, 200, 50) == 200);
  timer.update(kStart + kAfter, false);
  assert(timer.rests() && timer.steps(kStart + kAfter, 200, 50) == 200);
  assert(timer.steps(kStart + kAfter + RestTimer::kFadeMs / 2, 200, 50) == 125);
  assert(timer.steps(kStart + kAfter + RestTimer::kFadeMs, 200, 50) == 50);
  timer.update(kStart + 1, false);   // millis() began again: the rest goes on
  assert(timer.rests());
  timer.update(kStart + 2, true);
  assert(!timer.rests());

  assert(idleLight(240) == 160 && idleLight(30) == 25);   // a third less, still readable
  assert(idleLight(20) == 20 && idleLight(0) == 0);       // never brighter than before
  std::puts("rest timer tests passed");
}
