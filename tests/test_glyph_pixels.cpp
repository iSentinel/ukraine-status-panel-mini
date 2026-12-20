// Decode every original glyph using the firmware's streaming decoder.
// Fingerprints of geometry and all 4-bit levels come from the packed
// font tables at main 17251d2. Update them only for an intentional
// raster/font change, together with the screen references.
#include "MiniGlyphPixels.h"
#include "MiniSmoothFont.h"
#include <cassert>
#include <cstdio>
#include <vector>

using uspmini::GlyphPixels;

static void hashByte(uint64_t& hash, uint8_t value) {
  hash = (hash ^ value) * UINT64_C(1099511628211);
}

static void checkFont(const SmoothFont& font, uint64_t expected) {
  uint64_t hash = UINT64_C(14695981039346656037);
  hashByte(hash, font.lineHeight);
  hashByte(hash, font.inkTop);
  hashByte(hash, font.inkBottom);
  const auto read = [&font](uint32_t offset) { return font.bits[offset]; };
  for (uint16_t i = 0; i < font.count; ++i) {
    const auto& g = font.glyphs[i];
    hashByte(hash, uint8_t(g.cp));
    hashByte(hash, uint8_t(g.cp >> 8));
    hashByte(hash, g.w);
    hashByte(hash, g.h);
    hashByte(hash, uint8_t(g.dx));
    hashByte(hash, uint8_t(g.dy));
    hashByte(hash, g.advance);
    GlyphPixels sequential(read, g.offset);
    std::vector<uint8_t> values;
    const uint32_t count = uint32_t(g.w) * g.h;
    for (uint32_t j = 0; j < count; ++j) {
      const auto value = sequential.at(j);
      values.push_back(value);
      hashByte(hash, value);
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
  checkFont(kSmoothHuge, UINT64_C(0xdeb4a98c3e3ca866));
  checkFont(kSmoothClock, UINT64_C(0x3c75b8d6a5ce7c6a));
  checkFont(kSmoothBig, UINT64_C(0x4fa3ae8e2d8f8585));
  checkFont(kSmoothMid, UINT64_C(0xc28b61a3b704ba27));
  checkFont(kSmoothCity, UINT64_C(0xc1d79dc770426e97));
  checkFont(kSmoothText, UINT64_C(0x53a38bf90b455c6c));
  checkFont(kSmoothSmall, UINT64_C(0x69fa289167b4feb0));
  std::puts("All 571 glyphs: pixels and geometry match the baseline");
}
