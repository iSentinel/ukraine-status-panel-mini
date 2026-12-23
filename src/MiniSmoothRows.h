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
    // Fill only the margins. The decoder writes every visible ink pixel.
    int c = 0;
    if (r >= g.dy && r < g.dy + g.h) {
      for (; c < g.dx && c < g.advance; ++c) row[c] = palette[0];
      // Consume both overhangs even when they fall outside the cell.
      for (c = g.dx; c < g.dx + g.w; ++c) {
        const uint8_t level = pixels.next();
        if (c >= 0 && c < g.advance) row[c] = palette[level];
      }
      if (c < 0) c = 0;
    }
    for (; c < g.advance; ++c) row[c] = palette[0];
    used += g.advance;
    if (used + g.advance > kMaxAdvance || r + 1 == font.inkBottom) {
      write(buffer, used);
      used = 0;
    }
  }
}
}  // namespace uspmini
