#pragma once
#include <stdint.h>

namespace uspmini {
// Exact floor(value / 15) for RGB565 blends, where value <= 63 * 15.
// 1093 * 15 = 2^14 + 11 and 945 * 11 < 2^14, so the excess
// is less than 1/15 and cannot round any remainder up.
inline unsigned smoothScale(uint32_t value) {
  return (value * 1093u) >> 14;
}

// Colour between `bg` (level 0) and `fg` (level 15), per RGB565 channel.
inline uint16_t smoothMix(uint16_t fg, uint16_t bg, unsigned level) {
  const unsigned r = smoothScale((fg >> 11) * level + (bg >> 11) * (15 - level));
  const unsigned g = smoothScale(((fg >> 5) & 63) * level + ((bg >> 5) & 63) * (15 - level));
  const unsigned b = smoothScale((fg & 31) * level + (bg & 31) * (15 - level));
  return uint16_t((r << 11) | (g << 5) | b);
}
}  // namespace uspmini
