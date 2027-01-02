#pragma once
// Letters in any size, filled from their outlines (MiniOutlineFont.h), for
// the 480 x 480 screen. Edges are smooth.
//
// It draws into a picture in memory and needs no display, so the rules can
// be tried on a computer: tests/test_outline.cpp.
#include <stdint.h>

namespace uspmini {
/** One letter: its closed lines are kEnds[first] and the next `lines`. */
struct OutlineLetter { uint16_t code; int16_t advance; uint16_t first; uint8_t lines; };

struct OutlineFont {
  const int16_t (*points)[2];     // x to the right, y up, from the base line
  const uint16_t* ends;           // the point after the last one of each line
  const OutlineLetter* letters;   // in the order of their codes
  int16_t count, em, ascent, descent;   // `descent` is below 0
};

/** A picture in memory: RGB565 colours, row by row. */
struct Picture { uint16_t* points; int width, height; };

/** Size of a text: `points` is its height as designers count it, `stretch`
 *  makes only the height larger. */
struct TextSize {
  constexpr TextSize(float p, float s = 1) : points(p), stretch(s) {}
  float points, stretch;
};

/** Width of a text in points. */
float outlineWidth(const OutlineFont& font, const char* text, float points);

/**
 * Draw a text from `x` on, with the middle of its line on row `middle`.
 * What is outside the picture is left out.
 *
 * @return the x after the text
 */
float outlineText(const Picture& picture, const OutlineFont& font, const char* text, float x,
                  float middle, TextSize size, uint16_t color);
}  // namespace uspmini
