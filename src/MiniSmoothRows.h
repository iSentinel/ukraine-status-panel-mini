#pragma once
#include "MiniSmoothFont.h"
#include "MiniSmoothReader.h"

namespace uspmini {
// The generator checks that every character fits this buffer.
constexpr int kMaxAdvance = 48;

// The display accepts contiguous pixels and may overwrite them on transfer.
// Pack complete rows into the existing buffer, then refill it from scratch.
template <typename Write>
void smoothRows(const SmoothFont& font, const SmoothGlyph& g,
                const uint16_t (&palette)[16], Write write) {
  if (!g.advance || g.advance > kMaxAdvance) return;
  uint16_t buffer[kMaxAdvance];
  SmoothReader pixels(font.bits + g.offset);
  int used = 0;
  for (int r = font.inkTop; r < font.inkBottom; ++r) {
    uint16_t* row = buffer + used;
    const bool ink = r >= g.dy && r < g.dy + g.h;
    if (ink && !g.dx && g.w == g.advance) {
      for (int c = 0; c < g.w; ++c) row[c] = palette[pixels.next()];
    } else {
      for (int c = 0; c < g.advance; ++c) row[c] = palette[0];
      if (ink) {
        // Always consume clipped pixels to keep the next row aligned.
        for (int col = 0; col < g.w; ++col) {
          const int c = g.dx + col;
          const uint8_t level = pixels.next();
          if (c >= 0 && c < g.advance) row[c] = palette[level];
        }
      }
    }
    used += g.advance;
    if (used + g.advance > kMaxAdvance || r + 1 == font.inkBottom) {
      write(buffer, used);
      used = 0;
    }
  }
}
}  // namespace uspmini
