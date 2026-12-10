#include "MiniSmoothText.h"
#include "MiniFont.h"   // nextGlyph(): read one UTF-8 character
#include "Gfx.h"
#include <string.h>

namespace uspmini {
namespace {
// The widest character cell any font has (tools/make_fonts.py checks it).
constexpr int kMaxAdvance = 48;

// Find character `cp` in the font (binary search: glyphs are sorted).
// Returns false when the font does not have it.
bool findSmooth(const SmoothFont& font, uint16_t cp, SmoothGlyph& out) {
  int lo = 0, hi = int(font.count) - 1;
  while (lo <= hi) {
    const int mid = (lo + hi) / 2;
    memcpy_P(&out, &font.glyphs[mid], sizeof(out));
    if (out.cp == cp) return true;
    if (out.cp < cp) lo = mid + 1;
    else hi = mid - 1;
  }
  return false;
}

// Colour between `bg` (level 0) and `fg` (level 15), per RGB565 channel.
uint16_t mix(uint16_t fg, uint16_t bg, unsigned level) {
  const unsigned r = ((fg >> 11) * level + (bg >> 11) * (15 - level)) / 15;
  const unsigned g = (((fg >> 5) & 63) * level + ((bg >> 5) & 63) * (15 - level)) / 15;
  const unsigned b = ((fg & 31) * level + (bg & 31) * (15 - level)) / 15;
  return uint16_t((r << 11) | (g << 5) | b);
}

// Brightness level (0..15) of point (col, row) of the glyph's ink box.
unsigned level(const SmoothFont& font, const SmoothGlyph& g, int col, int row) {
  const uint32_t index = uint32_t(row) * g.w + uint32_t(col);
  const uint8_t byte = pgm_read_byte(font.bits + g.offset + index / 2);
  return index % 2 ? byte & 15 : byte >> 4;
}

// Draw one character cell at (x, y): its full width, but only the rows of
// the line that the font's characters can touch (inkTop..inkBottom).
void drawCell(const SmoothFont& font, const SmoothGlyph& g, int x, int y,
              const uint16_t (&palette)[16]) {
  uint16_t row[kMaxAdvance];
  gfxWindowBegin(x, y + font.inkTop, g.advance, font.inkBottom - font.inkTop);
  for (int r = font.inkTop; r < font.inkBottom; r++) {
    for (int c = 0; c < g.advance; c++) {
      const int col = c - g.dx, line = r - g.dy;
      const bool ink = col >= 0 && col < g.w && line >= 0 && line < g.h;
      row[c] = palette[ink ? level(font, g, col, line) : 0];
    }
    gfxWindowRow(row, g.advance);
  }
  gfxWindowEnd();
}
}  // namespace

int smoothWidth(const SmoothFont& font, const char* text) {
  int width = 0;
  SmoothGlyph g;
  while (text && *text) {
    const uint16_t cp = nextGlyph(text);
    if (findSmooth(font, cp, g) || findSmooth(font, ' ', g)) width += g.advance;
  }
  return width;
}

int smoothText(const SmoothFont& font, const char* text, int x, int y,
               uint16_t fg, uint16_t bg) {
  if (!gfxDev() || !text) return x;
  uint16_t palette[16];
  for (unsigned i = 0; i < 16; i++) palette[i] = mix(fg, bg, i);
  SmoothGlyph g;
  while (*text) {
    const uint16_t cp = nextGlyph(text);
    if (!findSmooth(font, cp, g) && !findSmooth(font, ' ', g)) continue;
    if (g.advance > kMaxAdvance || x < 0 || x + g.advance > 240) {
      x += g.advance;
      continue;
    }
    drawCell(font, g, x, y, palette);
    x += g.advance;
  }
  return x;
}

int smoothCentered(const SmoothFont& font, const char* text, int y,
                   uint16_t fg, uint16_t bg) {
  const int x = (240 - smoothWidth(font, text)) / 2;
  smoothText(font, text, x < 0 ? 0 : x, y, fg, bg);
  return x;
}
}  // namespace uspmini
