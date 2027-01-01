#pragma once
// The screens made for 240 x 240 points, made smaller: 172 x 172 points, the
// height of the long glass. Every new point is the mean colour of the 60/43
// old ones it covers in each direction, so thin lines do not get lost.
//
// Pure rules without a display. Tests: tests/test_strip.cpp.
#include <stdint.h>

namespace uspmini {
constexpr int kShrinkFrom = 240, kShrunkSize = 172;
// 240 / 172 = 60 / 43: an old point is 43 units wide, a new one 60.
constexpr int kShrinkOld = 43, kShrinkNew = 60;

/** The up to three old points under a new one, and their parts of 60. */
struct ShrinkPlace {
  uint8_t first;
  uint8_t part[3];
};
constexpr ShrinkPlace shrinkPlace(int at) {
  const int start = at * kShrinkNew, first = start / kShrinkOld;
  ShrinkPlace place{uint8_t(first), {}};
  for (int i = 0, left = kShrinkNew, room = kShrinkOld - start % kShrinkOld; left > 0; ++i) {
    const int part = room < left ? room : left;
    place.part[i] = uint8_t(part);
    left -= part;
    room = kShrinkOld;
  }
  return place;
}

/** The mean colour of the old points under (across, down). */
inline uint16_t shrinkPoint(const uint16_t* small, const ShrinkPlace& across,
                            const ShrinkPlace& down) {
  constexpr uint32_t kWhole = kShrinkNew * kShrinkNew;
  uint32_t r = kWhole / 2, g = r, b = r;   // rounds to the nearest
  for (int y = 0; y < 3 && down.part[y]; ++y)
    for (int x = 0; x < 3 && across.part[x]; ++x) {
      const uint16_t c = small[(down.first + y) * kShrinkFrom + across.first + x];
      const uint32_t part = uint32_t(down.part[y]) * across.part[x];
      r += (c >> 11) * part;
      g += (c >> 5 & 63) * part;
      b += (c & 31) * part;
    }
  return uint16_t(r / kWhole << 11 | g / kWhole << 5 | b / kWhole);
}

/**
 * Make one picture smaller.
 *
 * @param small 240 x 240 points, row by row
 * @param out   where the first point goes; `stride` points from row to row
 */
inline void shrink(const uint16_t* small, uint16_t* out, int stride) {
  ShrinkPlace places[kShrunkSize];
  for (int i = 0; i < kShrunkSize; ++i) places[i] = shrinkPlace(i);
  for (int y = 0; y < kShrunkSize; ++y, out += stride)
    for (int x = 0; x < kShrunkSize; ++x) out[x] = shrinkPoint(small, places[x], places[y]);
}
}  // namespace uspmini
