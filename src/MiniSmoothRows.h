#pragma once
#include "MiniSmoothFont.h"
#include "MiniSmoothReader.h"

namespace uspmini {
// The generator checks that every character fits this buffer. The larger
// screens also use the fonts of MiniLargeFont.h.
#if USP_FRAME_CANVAS
constexpr int kMaxAdvance = 72;
#else
constexpr int kMaxAdvance = 48;
#endif
// How many pixels go to the display at once (issue #468). A larger piece holds
// more whole rows, so there are fewer writes; two bytes of the stack each.
#if defined(ARDUINO_ARCH_ESP32)
constexpr int kRowPiece = 96;
#else
constexpr int kRowPiece = kMaxAdvance;
#endif

// The rows of one character cell, from font.inkTop down, one after another.
class SmoothCellRows {
 public:
  SmoothCellRows(const SmoothFont& font, const SmoothGlyph& g)
      : g_(g), pixels_(font.bits + g.offset), at_(font.inkTop) {}

  // Write the next row, g.advance pixels.
  void next(uint16_t* row, const uint16_t (&palette)[16]) {
    // Fill only the margins. The decoder writes every visible ink pixel.
    int c = 0;
    if (at_ >= g_.dy && at_ < g_.dy + g_.h) {
      for (; c < g_.dx && c < g_.advance; ++c) row[c] = palette[0];
      // Consume both overhangs even when they fall outside the cell.
      for (c = g_.dx; c < g_.dx + g_.w; ++c) {
        const uint8_t level = pixels_.next();
        if (c >= 0 && c < g_.advance) row[c] = palette[level];
      }
      if (c < 0) c = 0;
    }
    for (; c < g_.advance; ++c) row[c] = palette[0];
    ++at_;
  }

 private:
  const SmoothGlyph& g_;
  SmoothReader pixels_;
  int at_;
};

// The display accepts contiguous pixels and may overwrite them on transfer.
// Pack complete rows into the existing buffer, then refill it from scratch.
template <int Piece = kRowPiece, typename Write>
void smoothRows(const SmoothFont& font, const SmoothGlyph& g,
                const uint16_t (&palette)[16], Write write) {
  if (!g.advance || g.advance > kMaxAdvance) return;
  static_assert(Piece >= kMaxAdvance, "the widest row must fit");
  uint16_t buffer[Piece];
  SmoothCellRows rows(font, g);
  int used = 0;
  for (int r = font.inkTop; r < font.inkBottom; ++r) {
    rows.next(buffer + used, palette);
    used += g.advance;
    if (used + g.advance > Piece || r + 1 == font.inkBottom) {
      write(buffer, used);
      used = 0;
    }
  }
}
}  // namespace uspmini
