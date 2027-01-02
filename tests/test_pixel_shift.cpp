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
  // The night clock: each place once, and never near the one before.
  std::set<int> nights;
  NightPlace last = nightPlace(0);
  for (uint32_t minute = 0; minute < kNightColumns * kNightRows; ++minute) {
    const NightPlace p = nightPlace(minute);
    nights.insert(p.x * 1000 + p.y);
    if (minute) assert(std::abs(p.x - last.x) >= 50 && std::abs(p.y - last.y) >= 72);
    last = p;
  }
  assert(nights.size() == size_t(kNightColumns * kNightRows));
  std::puts("PASS: pixel shift uses all places in small even steps");
}
