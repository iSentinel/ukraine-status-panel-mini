#include "MiniAida64Fps.h"
#include <cassert>
#include <cstdio>
using namespace uspmini;
int main() {
  Aida64FpsHistory h;
  Aida64Sample s;
  s.valid = 128;
  s.values[7] = 6000;
  h.update(0, s);
  h.update(999, s);
  assert(h.count() == 1 && h.at(0) == 60);
  h.update(3000, s);
  assert(h.count() == 4 && h.at(1) == h.kMissing && h.at(3) == 60);
  for (uint32_t i = 4; i < 70; ++i) {
    s.values[7] = i * 100;
    h.update(i * 1000, s);
  }
  assert(h.count() == 60 && h.at(0) == 10 && h.at(59) == 69);
  h.update(200000, s);
  assert(h.count() == 1);
  s.values[7] = 0;
  h.update(200001, s);
  assert(!h.count());
  s.values[7] = 14400;
  h.update(UINT32_MAX - 500, s);
  h.update(499, s);
  assert(h.count() == 2 && h.at(1) == 144);
  s.valid = 0;
  h.update(500, s);
  assert(!h.count());
  // Check every logical index across multiple ring wraps.
  h.clear();
  s.valid = 128;
  for (uint32_t i = 1; i <= 240; ++i) {
    s.values[7] = i * 100;
    h.update(i * 1000, s);
    const unsigned count = i < h.kCount ? i : h.kCount;
    assert(h.count() == count);
    for (unsigned j = 0; j < count; ++j)
      assert(h.at(j) == i - count + 1 + j);
    assert(h.at(count) == h.kMissing);
  }
  // Old ring contents must remain inaccessible after a clear.
  h.clear();
  for (unsigned j = 0; j < h.kCount; ++j)
    assert(h.at(j) == h.kMissing);
  s.values[7] = 7500;
  h.update(300000, s);
  h.update(303000, s);
  assert(h.count() == 4);
  assert(h.at(0) == 75 && h.at(3) == 75);
  assert(h.at(1) == h.kMissing && h.at(2) == h.kMissing);
  for (unsigned j = 4; j < h.kCount; ++j)
    assert(h.at(j) == h.kMissing);
  // A gap just below the history horizon preserves the oldest reading.
  h.clear();
  h.update(1000, s);
  h.update(60000, s);
  assert(h.count() == h.kCount && h.at(0) == 75 && h.at(59) == 75);
  for (unsigned j = 1; j < 59; ++j) assert(h.at(j) == h.kMissing);
  // At exactly the horizon the previous history is no longer relevant.
  h.update(120000, s);
  assert(h.count() == 1 && h.at(0) == 75);
  std::printf("PASS FPS history: %zu bytes\n", sizeof(h));
}
