// All legal masks, every response key, and unknown keys versus the old lookup.
#include "MiniCoinCatalog.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace uspmini;

namespace {
unsigned checks = 0;
uint32_t original(uint32_t mask, const char* key, uint8_t& slot) {
  for (uint8_t i = 0; i < kCoinCount; ++i) {
    if ((mask & (uint32_t(1) << i)) && !strcmp(key, coinAt(i).key)) {
      const int at = coinSlot(mask, i);
      assert(at >= 0);
      slot = uint8_t(at);
      return uint32_t(1) << i;
    }
  }
  return 0;
}

void check(uint32_t mask, const char* key) {
  uint8_t before = 255, after = 255;
  const uint32_t old = original(mask, key, before);
  const uint32_t next = selectedCoinKey(mask, key, after);
  assert(old == next);
  if (old) assert(before == after && after < kCoinSlots);
  ++checks;
}

void allKeys(uint32_t mask) {
  assert(validCoinMask(mask));
  for (uint8_t i = 0; i < kCoinCount; ++i) check(mask, coinAt(i).key);
  check(mask, "");
  check(mask, "UNKNOWN");
  check(mask, "SOLUSDx");
}
}  // namespace

int main() {
  for (uint8_t i = 0; i < kCoinCount; ++i) {
    const uint32_t first = uint32_t(1) << i;
    allKeys(first);
    for (uint8_t j = i + 1; j < kCoinCount; ++j) {
      const uint32_t pair = first | (uint32_t(1) << j);
      allKeys(pair);
      for (uint8_t k = j + 1; k < kCoinCount; ++k)
        allKeys(pair | (uint32_t(1) << k));
    }
  }
  std::printf("PASS: %u selected coin key and slot comparisons\n", checks);
}
