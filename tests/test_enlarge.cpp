// Screens of 240 x 240 points enlarged to 420 x 420: which points are taken,
// and how their colours are mixed.
#include "MiniEnlarge.h"
#include <cassert>
#include <cstdio>
#include <vector>

using namespace uspmini;

static void testPlaces() {
  static_assert(enlargePlace(0).first == 0 && enlargePlace(0).share == 0);
  int before = 0;
  for (int at = 0; at < kEnlargedSize; ++at) {
    const EnlargePlace p = enlargePlace(at);
    assert(p.first >= before && p.first <= before + 1);   // no point is left out
    assert(p.second < kSmallSize && p.share < 4);
    assert(p.second == p.first + (p.share ? 1 : 0));
    before = p.first;
  }
  assert(before == kSmallSize - 1);
}

static void testColours() {
  assert(mixQuarters(0x1234, 0xFFFF, 0) == 0x1234);
  assert(mixQuarters(0xFFFF, 0xFFFF, 3) == 0xFFFF);
  assert(mixQuarters(0x0000, 0xFFFF, 2) == (15 << 11 | 31 << 5 | 15));
  // Each part of the colour is mixed alone: red never runs into green.
  assert(mixQuarters(0xF800, 0x07E0, 1) == (23 << 11 | 15 << 5));
  assert(mixQuarters(0x001F, 0x07E0, 3) == (47 << 5 | 7));
}

static void testPicture() {
  constexpr int kStride = kEnlargedSize + 7;
  constexpr uint16_t kBeside = 0xABCD;
  std::vector<uint16_t> small(kSmallSize * kSmallSize, 0x0000);
  std::vector<uint16_t> out(kStride * kEnlargedSize, kBeside);
  small.front() = small.back() = 0xFFFF;
  enlarge(small.data(), out.data(), kStride);
  const uint16_t* last = &out[kStride * (kEnlargedSize - 1)];
  assert(out[0] == 0xFFFF && out[1 + kStride] != 0 && out[3] == 0 && last[0] == 0);
  assert(last[kEnlargedSize - 1] == 0xFFFF);
  for (int y = 0; y < kEnlargedSize; ++y)
    for (int x = kEnlargedSize; x < kStride; ++x) assert(out[y * kStride + x] == kBeside);
}

int main() {
  testPlaces();
  testColours();
  testPicture();
  std::puts("PASS: enlarged screens");
}
