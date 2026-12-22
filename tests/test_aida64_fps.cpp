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
  std::printf("PASS FPS history: %zu bytes\n", sizeof(h));
}
