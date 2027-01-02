// The long glass: screens of 240 x 240 points made smaller, and the whole
// picture turned into the rows of the upright screen.
#include "MiniShrink.h"
#include "StripTurn.h"
#include <cassert>
#include <cstdio>
#include <vector>

using namespace uspmini;

// Every old point is used whole, and every new one gets 60 parts.
static void testPlaces() {
  std::vector<int> used(kShrinkFrom, 0);
  for (int at = 0; at < kShrunkSize; ++at) {
    const ShrinkPlace place = shrinkPlace(at);
    int parts = 0;
    for (int i = 0; i < 3; ++i) {
      if (!place.part[i]) continue;
      assert(place.first + i < kShrinkFrom);
      used[place.first + i] += place.part[i];
      parts += place.part[i];
    }
    assert(parts == kShrinkNew);
  }
  for (const int parts : used) assert(parts == kShrinkOld);
}

static void testColours() {
  constexpr int kStride = kShrunkSize + 5;
  constexpr uint16_t kBeside = 0xABCD;
  for (const uint16_t color : {uint16_t(0x0000), uint16_t(0xFFFF), uint16_t(0x1234)}) {
    const std::vector<uint16_t> small(kShrinkFrom * kShrinkFrom, color);
    std::vector<uint16_t> out(kStride * kShrunkSize, kBeside);
    shrink(small.data(), out.data(), kStride);
    for (int i = 0; i < int(out.size()); ++i)
      assert(out[i] == (i % kStride < kShrunkSize ? color : kBeside));
  }
  // A line one point wide stays visible, and nothing appears far from it.
  std::vector<uint16_t> small(kShrinkFrom * kShrinkFrom, 0);
  for (int y = 0; y < kShrinkFrom; ++y) small[y * kShrinkFrom + 120] = 0xFFFF;
  std::vector<uint16_t> out(kShrunkSize * kShrunkSize);
  shrink(small.data(), out.data(), kShrunkSize);
  assert((out[86] >> 11) > 20 && !out[84] && !out[88]);
}

// Row 0 of the upright screen is the left end of the picture, its first
// column the lower edge; upside down both are the other way round.
static void testTurn() {
  constexpr int kWidth = 6, kHeight = 3, kRows = 2;
  std::vector<uint16_t> picture;
  for (int y = 0; y < kHeight; ++y)
    for (int x = 0; x < kWidth; ++x) picture.push_back(uint16_t(y * 10 + x));
  uint16_t out[kRows * kHeight];
  for (int first = 0; first < kWidth; first += kRows)
    for (const bool over : {false, true}) {
      turnStrip(picture.data(), kWidth, kHeight, first, kRows, over, out);
      for (int i = 0; i < kRows * kHeight; ++i) {
        const int along = first + i / kHeight, across = i % kHeight;
        const int x = over ? kWidth - 1 - along : along, y = over ? across : kHeight - 1 - across;
        assert(out[i] == y * 10 + x);
      }
    }
}

int main() {
  testPlaces();
  testColours();
  testTurn();
  std::puts("PASS: the long glass");
}
