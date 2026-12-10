#pragma once
// Smooth (anti-aliased) text with the fonts of MiniSmoothFont.h.
//
// Every point of each character cell (the rows its font can touch) is
// written: the letter colour where
// the letter is, the background colour elsewhere, and a mix of both on the
// letter's edges. So new text over old text of the same width needs no
// clearing first, and the edges look smooth on the known background.
#include <stdint.h>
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
}  // namespace uspmini
