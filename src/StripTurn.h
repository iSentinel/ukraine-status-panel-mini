#pragma once
// Turns a picture lying on its long side into the rows of a screen that
// stands upright. Pure rules without a display. Tests: tests/test_strip.cpp.
#include <stdint.h>

namespace uspmini {
/**
 * Take `rows` rows of the upright screen, from `first` on.
 *
 * @param picture width x height points, row by row
 * @param over    the picture is shown upside down
 * @param out     rows * height points, row by row
 */
inline void turnStrip(const uint16_t* picture, int width, int height, int first, int rows,
                      bool over, uint16_t* out) {
  for (int column = 0; column < height; ++column) {
    const int y = over ? column : height - 1 - column;
    const uint16_t* from = picture + y * width;
    for (int row = 0; row < rows; ++row) {
      const int x = over ? width - 1 - (first + row) : first + row;
      out[row * height + column] = from[x];
    }
  }
}
}  // namespace uspmini
