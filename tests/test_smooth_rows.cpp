#include <cassert>
#include "MiniSmoothRows.h"

// Compare every output pixel with a one-row reference, including bearings.
static void check(const SmoothFont& font) {
  uint16_t palette[16];
  for (int i = 0; i < 16; ++i) palette[i] = 0x1234 + i;
  for (unsigned i = 0; i < font.count; ++i) {
    const auto& g = font.glyphs[i];
    uspmini::SmoothReader source(font.bits + g.offset);
    int r = font.inkTop;
    int calls = 0;
    uspmini::smoothRows(font, g, palette, [&](uint16_t* data, int n) {
      assert(n > 0 && n <= 48 && n % g.advance == 0);
      ++calls;
      for (int p = 0; p < n; p += g.advance, ++r) {
        assert(r < font.inkBottom);
        uint8_t levels[48] = {};
        if (r >= g.dy && r < g.dy + g.h) {
          for (int col = 0; col < g.w; ++col) {
            const int x = col + g.dx;
            const auto level = source.next();
            if (x >= 0 && x < g.advance) levels[x] = level;
          }
        }
        for (int x = 0; x < g.advance; ++x) {
          assert(data[p + x] == palette[levels[x]]);
          data[p + x] = 0;  // A display driver may modify the buffer.
        }
      }
    });
    assert(r == font.inkBottom);
    const int rows = 48 / g.advance;
    assert(calls == (r - font.inkTop + rows - 1) / rows);
  }
}

int main() {
  check(kSmoothHuge);
  check(kSmoothClock);
  check(kSmoothBig);
  check(kSmoothMid);
  check(kSmoothCity);
  check(kSmoothText);
  check(kSmoothSmall);
}
