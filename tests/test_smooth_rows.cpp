#include <cassert>
#include "MiniSmoothRows.h"
#include "MiniSmoothColor.h"

// Compare every output pixel with a one-row reference, including bearings.
template <int Piece> static void checkPieces(const SmoothFont& font) {
  uint16_t palette[16];
  for (int i = 0; i < 16; ++i) palette[i] = 0x1234 + i;
  for (unsigned i = 0; i < font.count; ++i) {
    const auto& g = font.glyphs[i];
    uspmini::SmoothReader source(font.bits + g.offset);
    int r = font.inkTop;
    int calls = 0;
    uspmini::smoothRows<Piece>(font, g, palette, [&](uint16_t* data, int n) {
      assert(n > 0 && n <= Piece && n % g.advance == 0);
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
    const int rows = Piece / g.advance;
    assert(calls == (r - font.inkTop + rows - 1) / rows);
  }
}

// The ESP8266 sends 48 pixels at once, the ESP32 boards 96. 144 is the next
// size to try on a board (issue #468).
static void check(const SmoothFont& font) {
  checkPieces<48>(font);
  checkPieces<96>(font);
  checkPieces<144>(font);
}

// Exercise cells narrower than the bearing and fully clipped rows.
// Literal levels change across rows so skipped input shifts visible pixels.
static void checkClipping() {
  static const uint8_t bits[] = {0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc};
  SmoothGlyph glyph = {};
  glyph.h = 2;
  const SmoothFont font = {&glyph, nullptr, bits, 1, 4, 0, 4, 0, 0};
  glyph.dy = 1;
  for (int dx = -8; dx <= 7; ++dx) {
    glyph.dx = dx;
    for (int width = 0; width <= 6; ++width) {
      glyph.w = width;
      for (int advance = 1; advance <= 48; ++advance) {
        glyph.advance = advance;
        check(font);
      }
    }
  }
}

// Cover every pair of channel values and every opacity in RGB565.
// The other channels must remain zero, including at full brightness.
static void checkChannel(unsigned mask, unsigned shift) {
  for (unsigned fg = 0; fg <= mask; ++fg) {
    for (unsigned bg = 0; bg <= mask; ++bg) {
      for (unsigned level = 0; level <= 15; ++level) {
        const unsigned expected = (fg * level + bg * (15 - level)) / 15;
        assert(uspmini::smoothMix(fg << shift, bg << shift, level) ==
               (expected << shift));
      }
    }
  }
}

int main() {
  for (unsigned n = 0; n <= 945; ++n) assert(uspmini::smoothScale(n) == n / 15);
  checkChannel(31, 11);
  checkChannel(63, 5);
  checkChannel(31, 0);
  checkClipping();
  check(kSmoothHuge);
  check(kSmoothClock);
  check(kSmoothBig);
  check(kSmoothMid);
  check(kSmoothCity);
  check(kSmoothText);
  check(kSmoothSmall);
}
