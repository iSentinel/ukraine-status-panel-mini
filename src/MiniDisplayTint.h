#pragma once

#include <stdint.h>

namespace uspmini {
// Exact floor(product / 100) for RGB565 channels times a byte gain.
// 5243 * 100 = 2^19 + 12. At product <= 63 * 255 the excess is
// below 1/100, so it cannot round an integer remainder up.
inline uint32_t displayGainScale(uint32_t product) {
  return (product * 5243u) >> 19;
}

inline uint16_t displayTint(uint16_t color, uint8_t red, uint8_t green,
                            uint8_t blue) {
  if (red == 100 && green == 100 && blue == 100) return color;
  uint32_t r = displayGainScale(((color >> 11) & 31u) * red);
  uint32_t g = displayGainScale(((color >> 5) & 63u) * green);
  uint32_t b = displayGainScale((color & 31u) * blue);
  if (r > 31) r = 31;
  if (g > 63) g = 63;
  if (b > 31) b = 31;
  return uint16_t((r << 11) | (g << 5) | b);
}
}  // namespace uspmini
