#include <cassert>
#include "MiniSmoothFont.h"
#include "MiniSmoothReader.h"

// Golden hashes from the untrimmed fonts. Reconstruct the entire cell so
// removing zero borders is harmless, but a shifted glyph breaks the test.
static void check(const SmoothFont& font, uint32_t expected) {
  uint32_t hash = 2166136261u;
  for (unsigned i = 0; i < font.count; ++i) {
    const auto& g = font.glyphs[i];
    uspmini::SmoothReader pixels(font.bits + g.offset);
    assert(g.dy >= 0 && g.dy + g.h <= font.lineHeight);
    for (int row = 0; row < font.lineHeight; ++row) {
      // Include overhangs too. A signed four-bit bearing ranges from -8 to 7.
      uint8_t line[8 + 7 + 63] = {};
      if (row >= g.dy && row < g.dy + g.h)
        for (int col = 0; col < g.w; ++col)
          line[8 + g.dx + col] = pixels.next();
      for (const auto level : line) hash = (hash ^ level) * 16777619u;
    }
  }
  assert(hash == expected);
}

int main() {
  check(kSmoothHuge, 0x0c0337a1u);
  check(kSmoothClock, 0x626449b2u);
  check(kSmoothBig, 0xf40daf4fu);
  check(kSmoothMid, 0x8f38e948u);
  check(kSmoothCity, 0x9cb61263u);
  check(kSmoothText, 0x2ac36edau);
  check(kSmoothSmall, 0x446b12abu);
}
