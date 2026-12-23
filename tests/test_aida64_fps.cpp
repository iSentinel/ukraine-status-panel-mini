#include "MiniAida64Fps.h"
#include <cassert>
#include <cstdio>
using namespace uspmini;
// Lowest and average rate of the kept minute; missing seconds are left out.
static void stats() {
  Aida64FpsHistory h;
  assert(!aidaFpsStats(h).known);
  Aida64Sample s;
  s.valid = 128;
  const int rates[] = {60, 30, 91};
  for (int i = 0; i < 3; ++i) {
    s.values[7] = rates[i] * 100;
    h.update(1000u * i, s);
  }
  auto st = aidaFpsStats(h);
  assert(st.known && st.low == 30 && st.mean == 60);  // 181 / 3 = 60.3
  s.values[7] = 12000;
  h.update(6000, s);   // seconds 3 to 5 are missing
  st = aidaFpsStats(h);
  assert(h.count() == 7 && st.low == 30 && st.mean == 75);  // 301 / 4 = 75.25
}

int main() {
  stats();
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
  // Exhaust every ring position and gap, including timer wrap.
  for (unsigned initial = 1; initial <= 120; ++initial) {
    for (unsigned gap = 1; gap <= 60; ++gap) {
      h.clear();
      uint32_t now = UINT32_MAX - 90000;
      for (unsigned i = 1; i <= initial; ++i) {
        s.values[7] = i * 100;
        h.update(now, s);
        now += 1000;
      }
      s.values[7] = 99900;
      h.update(now - 1000 + gap * 1000, s);
      const unsigned total = initial + gap;
      const unsigned count = gap == 60 ? 1 : (total < 60 ? total : 60);
      assert(h.count() == count);
      for (unsigned j = 0; j < count; ++j) {
        const unsigned index = total - count + j + 1;
        const uint16_t expected = index == total ? 999 :
            index <= initial ? uint16_t(index) : h.kMissing;
        assert(h.at(j) == expected);
      }
      assert(h.at(count) == h.kMissing);
    }
  }
  // Late delivery must not shift the next one-second boundary.
  h.clear();
  s.values[7] = 6000;
  h.update(0, s);
  h.update(1010, s);
  s.values[7] = 9000;
  h.update(2000, s);
  assert(h.count() == 3 && h.at(2) == 90);
  assert(h.lastSampleMs() == 2000);
  h.update(2999, s);
  assert(h.count() == 3);
  h.update(4005, s);
  assert(h.count() == 5 && h.at(3) == h.kMissing);
  h.update(64005, s);
  assert(h.count() == 1 && h.at(0) == 90);
  // Exercise jitter across the uint32_t millis rollover.
  h.clear();
  const uint32_t start = UINT32_MAX - 1300;
  for (uint32_t i = 0; i < 120; ++i) {
    s.values[7] = (i + 1) * 100;
    h.update(start + i * 1000 + (i % 2) * 10, s);
  }
  assert(h.count() == 60);
  for (unsigned i = 0; i < 60; ++i) assert(h.at(i) == i + 61);
  std::printf("PASS FPS history: %zu bytes\n", sizeof(h));
}
