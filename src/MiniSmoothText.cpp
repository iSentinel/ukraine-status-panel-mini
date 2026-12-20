#include "MiniSmoothText.h"
#include "MiniSmoothRows.h"
#include "MiniSmoothFit.h"
#include "Gfx.h"
#include <string.h>

namespace uspmini {
namespace {
// Colour between `bg` (level 0) and `fg` (level 15), per RGB565 channel.
uint16_t mix(uint16_t fg, uint16_t bg, unsigned level) {
  const unsigned r = ((fg >> 11) * level + (bg >> 11) * (15 - level)) / 15;
  const unsigned g = (((fg >> 5) & 63) * level + ((bg >> 5) & 63) * (15 - level)) / 15;
  const unsigned b = ((fg & 31) * level + (bg & 31) * (15 - level)) / 15;
  return uint16_t((r << 11) | (g << 5) | b);
}

// Draw one character cell at (x, y): its full width, but only the rows of
// the line that the font's characters can touch (inkTop..inkBottom).
void drawCell(const SmoothFont& font, const SmoothGlyph& g, int x, int y,
              const uint16_t (&palette)[16]) {
  gfxWindowBegin(x, y + font.inkTop, g.advance, font.inkBottom - font.inkTop);
  smoothRows(font, g, palette, [](uint16_t* data, int count) {
    gfxWindowRow(data, count);
  });
  gfxWindowEnd();
}
}  // namespace

int smoothWidth(const SmoothFont& font, const char* text) {
  int width = 0;
  while (text && *text) width += smoothAdvance(font, nextGlyph(text));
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
    if (!g.advance || g.advance > kMaxAdvance || x < 0 || x + g.advance > 240) {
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
