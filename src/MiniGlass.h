#pragma once
// The way of every picture to the 480 x 480 glass (build flag
// USP_SQUARE_SCREEN):
//
// 1. A screen is drawn in the canvas: one made for this glass
//    (MiniSquare.h), or one of 240 x 240 points, enlarged.
// 2. The whole picture moves a little every minute, so the same points of
//    the AMOLED do not shine all day (MiniPixelShift.h).
// 3. The curtain or another window lies above it (MiniCurtain.h).
// 4. Only the changed rows go to the glass (FrameCanvas).
#include "FrameCanvas.h"
#include "MiniOutline.h"

namespace uspmini {
/** The canvas that all the screens are drawn in. */
FrameCanvas& squareCanvas();
/** The same points, for texts in any size (MiniOutline.h). */
Picture squarePicture();

/** Draws a window above the screen. */
using GlassWindow = void (*)(FrameCanvas&);
/** Lay `window` above every picture from now on and draw it now; call it
 *  again when it changed. nullptr takes it away. False: there is no memory
 *  for it, nothing is drawn; it is asked for again after a minute. */
bool squareWindow(GlassWindow window);

/** A new screen stands in the canvas: show it. */
void squareShow();
/** Enlarge the small picture into the canvas and show it, when something
 *  was drawn in it. */
void squareShowSmall();
/** The minute of the last picture is over: draw the screen again, so that
 *  it moves on. */
bool squareMoveDue();
}  // namespace uspmini
