#include <cassert>
#include "MiniDisplayTint.h"

static unsigned reference(unsigned channel, unsigned gain, unsigned limit) {
  const unsigned scaled = channel * gain / 100;
  return scaled > limit ? limit : scaled;
}

int main() {
  using uspmini::displayTint;
  for (unsigned p = 0; p <= 63 * 255; ++p) {
    assert(uspmini::displayGainScale(p) == p / 100);
  }
  for (unsigned c = 0; c <= 0xFFFF; ++c) {
    assert(displayTint(c, 100, 100, 100) == c);
    for (unsigned gain = 0; gain <= 255; ++gain) {
      const unsigned red = gain, green = (gain + 83) & 255;
      const unsigned blue = (gain + 171) & 255;
      const unsigned expected = (reference(c >> 11, red, 31) << 11) |
          (reference((c >> 5) & 63, green, 63) << 5) |
           reference(c & 31, blue, 31);
      assert(displayTint(c, red, green, blue) == expected);
    }
  }
}
