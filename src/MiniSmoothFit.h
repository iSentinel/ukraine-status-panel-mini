#pragma once
#include "MiniFont.h"
#include "MiniSmoothFont.h"

namespace uspmini {
// Find character `cp` in the font (binary search: glyphs are sorted).
// Returns false when the font does not have it.
inline bool findSmooth(const SmoothFont& font, uint16_t cp, SmoothGlyph& out) {
  int lo = 0, hi = int(font.count) - 1;
  while (lo <= hi) {
    const int mid = (lo + hi) / 2;
#ifdef ARDUINO
    memcpy_P(&out, &font.glyphs[mid], sizeof(out));
#else
    out = font.glyphs[mid];
#endif
    if (out.cp == cp) return true;
    if (out.cp < cp) lo = mid + 1;
    else hi = mid - 1;
  }
  return false;
}

inline int smoothAdvance(const SmoothFont& font, uint16_t cp) {
  SmoothGlyph g;
  return findSmooth(font, cp, g) || findSmooth(font, ' ', g) ? g.advance : 0;
}

// Return the displayed width and copy only whole characters. The source
// may also be the destination. Keep unsupported four-byte sequences together
// even though nextGlyph renders their bytes as separate fallback glyphs.
inline int smoothFit(const SmoothFont& font, const char* text, char* out,
                     size_t capacity, int limit) {
  if (!capacity) return 0;
  const char* p = text ? text : "";
  const char* start = p;
  int width = 0;
  while (*p) {
    const char* next = p;
    int advance = 0;
    do {
      advance += smoothAdvance(font, nextGlyph(next));
    } while ((uint8_t(*next) & 0xc0) == 0x80);
    if (size_t(next - start) >= capacity || width + advance > limit) break;
    width += advance;
    p = next;
  }
  const size_t bytes = size_t(p - start);
  if (out != start && bytes) memmove(out, start, bytes);
  out[bytes] = 0;
  return width;
}
}  // namespace uspmini
