#pragma once
// Small parts of the screens for the square 480 x 480 glass (MiniSquare.h,
// MiniCurtain.h): texts in any size, pictures of a few lines, colours.
#include <stdint.h>
#include "FrameCanvas.h"
#include "MiniOutline.h"

namespace uspmini {
constexpr int kSquare = 480;       // points on each side of the glass
constexpr int kSquareCorner = 70;  // its round corners, measured on a photo

/** Pictures that are drawn like letters. The first ones are the kinds of
 *  threats, in the order of threatAt(). */
enum class Sign : uint8_t { Ballistic, Missile, Bomb, Mig, Drone, Other, Bolt };

enum class Side : uint8_t { Left, Middle, Right };

/** A text and how it looks. */
struct SquareText {
  const char* text;
  float size;       // smaller when there is no room, but at least kSmallestText
  uint16_t color;
  Side side = Side::Left;   // which end of the text stands at x
  int room = kSquare;       // points it may take
};
constexpr float kSmallestText = 13;

/** Draw a text with the middle of its line on row `y`. One that is too long
 *  gets smaller, and at last it is cut and ends with "...".
 *  @return its width */
float squareText(FrameCanvas& canvas, int x, int y, const SquareText& text);

/** A sign with its middle at (x, y), `size` points high. */
void squareSign(FrameCanvas& canvas, Sign sign, float x, float y, float size, uint16_t color);
/** A kind of threat in its colour, on a black tile of `size` points. */
void squareThreat(FrameCanvas& canvas, uint8_t kind, float x, float y, float size);

void squareWifi(FrameCanvas& canvas, int x, int y, uint16_t color);
/** A clock face without digits. */
void squareClockSign(FrameCanvas& canvas, int x, int y, int radius, uint16_t color, uint16_t back);

/** What the owner sees of the battery. */
struct BatteryLook {
  bool shown = false;   // the board has one
  bool external = false;
  uint8_t percent = 0;
};
void squareBattery(FrameCanvas& canvas, int x, int y, const BatteryLook& battery, uint16_t muted,
                   uint16_t back);

/** Colour between `back` and `color`; `part` is 0..15. */
uint16_t squareMix(uint16_t color, uint16_t back, unsigned part);
/** Black or white: what can be read on `back`. */
uint16_t readableOn(uint16_t back);
}  // namespace uspmini
