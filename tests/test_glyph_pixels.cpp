// Golden hashes of the original rendered cells at 09f09f9, including
// every background pixel, advance and redraw band. Storage rectangles
// and offsets may change without changing the displayed text.
#include "MiniGlyphPixels.h"
#include "MiniSmoothFont.h"
#include <cassert>
#include <cstdio>
#include <vector>

using uspmini::GlyphPixels;

static void hashByte(uint64_t& hash, uint8_t value) {
  hash = (hash ^ value) * UINT64_C(1099511628211);
}

static void checkFont(const SmoothFont& font, size_t bytes, uint64_t expected) {
  uint64_t hash = UINT64_C(14695981039346656037);
  hashByte(hash, font.lineHeight);
  hashByte(hash, font.inkTop);
  hashByte(hash, font.inkBottom);
  const auto read = [&font, bytes](uint32_t offset) {
    assert(offset < bytes);
    return font.bits[offset];
  };
  for (uint16_t i = 0; i < font.count; ++i) {
    const auto& g = font.glyphs[i];
    hashByte(hash, uint8_t(g.cp));
    hashByte(hash, uint8_t(g.cp >> 8));
    hashByte(hash, g.advance);
    GlyphPixels sequential(read, g.offset);
    std::vector<uint8_t> values;
    const uint32_t count = uint32_t(g.w) * g.h;
    for (uint32_t j = 0; j < count; ++j) {
      const auto value = sequential.at(j);
      values.push_back(value);
    }
    for (int y = font.inkTop; y < font.inkBottom; ++y) {
      for (int x = 0; x < g.advance; ++x) {
        const int col = x - g.dx, row = y - g.dy;
        const bool ink = col >= 0 && col < g.w && row >= 0 && row < g.h;
        hashByte(hash, ink ? values[row * g.w + col] : 0);
      }
    }
    // Simulate cropped ink boxes: skip points, including complete runs,
    // and repeat reads at the same position.
    GlyphPixels cropped(read, g.offset);
    for (uint32_t j = 3; j < count; j += 7) {
      assert(cropped.at(j) == values[j]);
      assert(cropped.at(j) == values[j]);
    }
  }
  assert(hash == expected);
}

int main() {
  checkFont(kSmoothHuge, sizeof(kSmoothHugeBits), UINT64_C(0xffc40e1cddb9243f));
  checkFont(kSmoothClock, sizeof(kSmoothClockBits), UINT64_C(0x6d6b6163e64f764c));
  checkFont(kSmoothBig, sizeof(kSmoothBigBits), UINT64_C(0xb665e76bf4eaba68));
  checkFont(kSmoothMid, sizeof(kSmoothMidBits), UINT64_C(0xf84182588ae4c0aa));
  checkFont(kSmoothCity, sizeof(kSmoothCityBits), UINT64_C(0xd7672dbb412fe0fa));
  checkFont(kSmoothText, sizeof(kSmoothTextBits), UINT64_C(0x0a597a419065b03d));
  checkFont(kSmoothSmall, sizeof(kSmoothSmallBits), UINT64_C(0x050412fb7e5a3f73));
  std::puts("All 571 glyphs: rendered pixels and layout match the baseline");
}
