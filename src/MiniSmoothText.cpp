#include "MiniSmoothText.h"
#include "MiniSmoothRows.h"
#include "MiniSmoothColor.h"
#include "MiniSmoothFit.h"
#include "Gfx.h"
#include <Arduino_GFX_Library.h>
#include <string.h>

namespace uspmini {
namespace {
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

// The rows of a character, asked for by number. The numbers must grow.
class RowsByNumber {
 public:
  RowsByNumber(const SmoothFont& font, const SmoothGlyph& g) : rows_(font, g) {}
  void read(int wanted, uint16_t* row, const uint16_t (&palette)[16]) {
    for (; next_ <= wanted; ++next_) rows_.next(row, palette);
  }

 private:
  SmoothCellRows rows_;
  int next_ = 0;
};

// Draw one digit of a turning card: `was` and `now` are its old and new
// glyph. Rows are counted from the top of the digit.
void drawFlipCell(const SmoothFont& font, const SmoothGlyph& was, const SmoothGlyph& now,
                  int x, int y, FlipStep step, const uint16_t (&palette)[16], uint16_t gap) {
  const int width = now.advance, rows = font.inkBottom - font.inkTop;
  // The same middle as topFor() and flipDigits() of MiniMode.cpp use.
  const int gapTop = (font.inkTop + font.inkBottom) / 2 - font.inkTop - kFlipHinge / 2;
  const int gapEnd = gapTop + kFlipHinge;
  const int half = step.lower ? rows - gapEnd : gapTop;
  const int moving = half * step.part / 6;           // rows of the moving half
  const int edge = step.lower ? gapEnd + moving - 1 : gapTop - moving;
  RowsByNumber oldRows(font, was), newRows(font, now);
  uint16_t row[kMaxAdvance];
  gfxWindowBegin(x, y + font.inkTop, width, rows);
  for (int r = 0; r < rows; ++r) {
    if (r == edge || (r >= gapTop && r < gapEnd)) {
      for (int c = 0; c < width; ++c) row[c] = gap;
    } else if (r < gapTop) {
      if (step.lower || r < edge) newRows.read(r, row, palette);
      else oldRows.read((r - edge) * half / moving, row, palette);   // the folding half
    } else if (step.lower && r < edge) {
      newRows.read(gapEnd + (r - gapEnd) * half / moving, row, palette);   // the opening half
    } else {
      oldRows.read(r, row, palette);
    }
    gfxWindowRow(row, width);
  }
  gfxWindowEnd();
}
}  // namespace

void smoothFlip(const SmoothFont& font, const char* from, const char* to, int x, int y,
                FlipStep step, const FlipColors& colors) {
  if (!gfxDev()) return;
  uint16_t palette[16];
  for (unsigned i = 0; i < 16; i++) palette[i] = smoothMix(colors.digits, colors.card, i);
  SmoothGlyph was, now;
  while (*from && *to) {
    if (!findSmooth(font, nextGlyph(from), was) || !findSmooth(font, nextGlyph(to), now)) return;
    if (was.advance != now.advance || now.advance > kMaxAdvance) return;
    drawFlipCell(font, was, now, x, y, step, palette, colors.gap);
    x += now.advance;
  }
}

int smoothWidth(const SmoothFont& font, const char* text) {
  int width = 0;
  while (text && *text) width += smoothAdvance(font, nextGlyph(text));
  return width;
}

int smoothText(const SmoothFont& font, const char* text, int x, int y,
               uint16_t fg, uint16_t bg) {
  if (!gfxDev() || !text) return x;
  uint16_t palette[16];
  for (unsigned i = 0; i < 16; i++) palette[i] = smoothMix(fg, bg, i);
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

void smoothClearBeside(const SmoothFont& font, int from, int to, int left, int right, int y,
                       uint16_t bg) {
  if (!gfxDev()) return;
  const int top = y + font.inkTop, height = font.inkBottom - font.inkTop;
  if (from > left) gfxDev()->fillRect(left, top, from - left, height, bg);
  if (to < right) gfxDev()->fillRect(to, top, right - to, height, bg);
}

void smoothRow(const SmoothFont& font, const char* text, int x, int left, int right, int y,
               uint16_t fg, uint16_t bg) {
  smoothClearBeside(font, x, x + smoothWidth(font, text), left, right, y, bg);
  smoothText(font, text, x, y, fg, bg);
}
}  // namespace uspmini
