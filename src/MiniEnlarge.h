#pragma once
// The screens made for 240 x 240 points, enlarged to 420 x 420 points: the
// largest square that stays clear of the round corners of the 480 x 480
// glass. Four points become seven; where a new point lies on two old ones
// their colours are mixed, so the letters stay even.
//
// Pure rules without a display. Tests: tests/test_enlarge.cpp.
#include <stdint.h>

namespace uspmini {
constexpr int kSmallSize = 240, kEnlargedSize = 420;

/** Where a point of the enlarged picture comes from. */
struct EnlargePlace {
  uint8_t first, second;   // the two old points
  uint8_t share;           // quarters of the second one, 0..3
};
constexpr EnlargePlace enlargePlace(int at) {
  const int start = at * 4, first = start / 7, inside = 7 - start % 7;
  const uint8_t share = inside >= 4 ? 0 : uint8_t(4 - inside);
  return {uint8_t(first), uint8_t(share ? first + 1 : first), share};
}

/** Mix two colours; `share` are quarters of `b`. */
inline uint16_t mixQuarters(uint16_t a, uint16_t b, uint8_t share) {
  if (!share || a == b) return a;
  // Green apart from red and blue: each part has room above it.
  constexpr uint32_t kParts = 0x07E0F81F;
  const uint32_t x = (a | uint32_t(a) << 16) & kParts, y = (b | uint32_t(b) << 16) & kParts;
  const uint32_t mixed = ((x * (4u - share) + y * share) >> 2) & kParts;
  return uint16_t(mixed | mixed >> 16);
}

/**
 * Enlarge one picture.
 *
 * @param small 240 x 240 points, row by row
 * @param out   where the first point goes; `stride` points from row to row
 */
inline void enlarge(const uint16_t* small, uint16_t* out, int stride) {
  EnlargePlace places[kEnlargedSize];
  for (int i = 0; i < kEnlargedSize; ++i) places[i] = enlargePlace(i);
  for (int y = 0; y < kEnlargedSize; ++y, out += stride) {
    const EnlargePlace& down = places[y];
    const uint16_t *upper = small + down.first * kSmallSize, *lower = small + down.second * kSmallSize;
    for (int x = 0; x < kEnlargedSize; ++x) {
      const EnlargePlace& at = places[x];
      const uint16_t top = mixQuarters(upper[at.first], upper[at.second], at.share);
      out[x] = down.share ? mixQuarters(top, mixQuarters(lower[at.first], lower[at.second], at.share),
                                        down.share)
                          : top;
    }
  }
}
}  // namespace uspmini
