#pragma once
#include "MiniFont.h"
#include "MiniSmoothFont.h"

namespace uspmini {
// Probe only the code point. The returned pointer may refer to flash.
inline const SmoothGlyph* smoothGlyphAtCode(const SmoothFont& font, uint16_t cp) {
  if (font.denseText) {
    if (cp >= ' ' && cp <= '~') return font.glyphs + (cp - ' ');
    if (cp >= 0x410 && cp <= 0x44f)
      return font.glyphs + kSmoothCyrillicStart + (cp - 0x410);
  } else if (font.clockStartPlusOne && cp >= '0' && cp <= ':')
    return font.glyphs + (font.clockStartPlusOne - 1) + (cp - '0');
  int lo = 0, hi = int(font.count) - 1;
  while (lo <= hi) {
    const int mid = (lo + hi) / 2;
    const SmoothGlyph* glyph = font.glyphs + mid;
#ifdef ARDUINO
    uint16_t code;
    memcpy_P(&code, font.codes + mid, sizeof(code));
#else
    const uint16_t code = font.codes[mid];
#endif
    if (code == cp) return glyph;
    if (code < cp) lo = mid + 1;
    else hi = mid - 1;
  }
  return nullptr;
}

inline bool findSmooth(const SmoothFont& font, uint16_t cp, SmoothGlyph& out) {
  const auto* glyph = smoothGlyphAtCode(font, cp);
  if (!glyph) return false;
#ifdef ARDUINO
  memcpy_P(&out, glyph, sizeof(out));
#else
  out = *glyph;
#endif
  return true;
}

inline int smoothAdvance(const SmoothFont& font, uint16_t cp) {
  const auto* glyph = smoothGlyphAtCode(font, cp);
  if (!glyph) glyph = smoothGlyphAtCode(font, ' ');
  if (!glyph) return 0;
#ifdef ARDUINO
  return pgm_read_byte(&glyph->advance);
#else
  return glyph->advance;
#endif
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
