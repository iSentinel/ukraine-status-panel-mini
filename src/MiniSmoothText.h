#pragma once
// Smooth (anti-aliased) text with the fonts of MiniSmoothFont.h.
//
// Every point of each character cell (the rows its font can touch) is
// written: the letter colour where
// the letter is, the background colour elsewhere, and a mix of both on the
// letter's edges. So new text over old text of the same width needs no
// clearing first, and the edges look smooth on the known background.
#include <stdint.h>
#include "MiniFlipClock.h"
#include "MiniSmoothFont.h"

namespace uspmini {
/** Width in points of `text` (UTF-8). Unknown characters count as spaces. */
int smoothWidth(const SmoothFont& font, const char* text);
/** Draw `text` with the top-left corner of its first cell at (x, y).
 *  Returns the x where the next character would start. A character that
 *  would not fit on the 240-point wide screen is left out. */
int smoothText(const SmoothFont& font, const char* text, int x, int y,
               uint16_t fg, uint16_t bg);
/** Draw `text` centred on the screen; returns its left x. */
int smoothCentered(const SmoothFont& font, const char* text, int y,
                   uint16_t fg, uint16_t bg);
/** Clear the row of a text on both sides of it: from `left` to `from` and
 *  from `to` to `right`. The text itself then covers its own place, so new
 *  text over old text of another width does not blink. */
void smoothClearBeside(const SmoothFont& font, int from, int to, int left, int right, int y,
                       uint16_t bg);
/** Draw `text` from `x` on in the row from `left` to `right`, without
 *  blinking (smoothClearBeside()). Nothing of an older text stays there. */
void smoothRow(const SmoothFont& font, const char* text, int x, int left, int right, int y,
               uint16_t fg, uint16_t bg);
/** Colours of a flip card. */
struct FlipColors {
  uint16_t digits, card, gap;   // `gap`: between the halves, and the moving edge
};
/** Draw picture `step` of a card that turns from the text `from` to `to`, at
 *  the place where smoothText() puts the standing text. Both texts have the
 *  same length, and their characters the same width (digits). */
void smoothFlip(const SmoothFont& font, const char* from, const char* to, int x, int y,
                FlipStep step, const FlipColors& colors);
}  // namespace uspmini
