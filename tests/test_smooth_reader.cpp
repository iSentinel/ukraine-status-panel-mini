#include <cassert>
#include "MiniSmoothFont.h"
#include "MiniSmoothReader.h"

// FNV-1a over the original uncompressed brightness levels, excluding padding.
static void check(const SmoothFont& font, uint32_t expected) {
  uint32_t hash = 2166136261u;
  for (unsigned i = 0; i < font.count; ++i) {
    const auto& g = font.glyphs[i];
    uspmini::SmoothReader pixels(font.bits + g.offset);
    for (int p = 0; p < g.w * g.h; ++p)
      hash = (hash ^ pixels.next()) * 16777619u;
  }
  assert(hash == expected);
}

int main() {
  check(kSmoothHuge, 0xee7fd2fdu);
  check(kSmoothClock, 0xa6f347b4u);
  check(kSmoothBig, 0x32e1173du);
  check(kSmoothMid, 0xd82c247au);
  check(kSmoothCity, 0x3a181427u);
  check(kSmoothText, 0x575d8088u);
  check(kSmoothSmall, 0xde17a32bu);
}
