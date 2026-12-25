#pragma once
// Writes the picture of the stand-in panel (Arduino_GFX_Library.h) for the
// Python side of the screen tests and of the simulator. Never on target
// include paths.
#include <cstdint>
#include <cstdio>

#include <Arduino_GFX_Library.h>

/** Write `pixels` (the whole screen, RGB565) to `out` as a PPM picture:
 *  a short header and the points, 8 bits a colour. False when it failed. */
inline bool writePpm(const uint16_t* pixels, FILE* out) {
  std::fprintf(out, "P6\n%d %d\n255\n", Arduino_GFX::kWidth, Arduino_GFX::kHeight);
  for (int i = 0; i < Arduino_GFX::kWidth * Arduino_GFX::kHeight; ++i) {
    const uint16_t c = pixels[i];
    // RGB565: 5 bits of red, 6 of green, 5 of blue, spread to 0..255.
    const unsigned char rgb[3] = {uint8_t((c >> 11) * 255 / 31),
                                  uint8_t(((c >> 5) & 63) * 255 / 63),
                                  uint8_t((c & 31) * 255 / 31)};
    std::fwrite(rgb, 1, 3, out);
  }
  return !std::ferror(out);
}
