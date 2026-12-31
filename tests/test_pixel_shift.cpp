// AMOLED care: every place is used, and one step is always small and even.
#include "MiniPixelShift.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <set>

using namespace uspmini;

int main() {
  std::set<int> places;
  PixelShift before = pixelShift(0);
  for (uint32_t minute = 0; minute < 200; ++minute) {
    const PixelShift s = pixelShift(minute);
    assert(std::abs(s.x) <= kShiftReach && std::abs(s.y) <= kShiftReach);
    assert(s.x % 2 == 0 && s.y % 2 == 0);
    if (minute) assert(std::abs(s.x - before.x) + std::abs(s.y - before.y) == 2);
    places.insert(s.x * 100 + s.y);
    before = s;
  }
  assert(places.size() == kShiftPlaces);
  std::puts("PASS: pixel shift uses all places in small even steps");
}
