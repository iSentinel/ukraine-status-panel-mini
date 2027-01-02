#pragma once
// The screens made for the long glass of 640 x 172 points (build flag
// USP_STRIP_SCREEN): the clock with the weather, the air alert, the weather
// and the power cuts. Every other screen is made for 240 x 240 points: it is
// shown smaller, at the left edge, with the time and the state of the alert
// beside it.
//
// Here is only how they look. MiniStripView.h fills the structures with the
// data and the words; they are the ones of the round screens (MiniRound.h).
// An empty text is not drawn.
#include <stdint.h>
#include "FrameCanvas.h"
#include "MiniRound.h"

namespace uspmini {
/** The canvas that all the screens are drawn in. */
FrameCanvas& stripCanvas();

/** The power cuts of today and tomorrow. */
struct StripPower {
  RoundPower power;
  const PowerDay* tomorrow = nullptr;   // nullptr: no plan yet
  char names[2][24] = {};               // "Сьогодні", "Завтра"
};

void drawStripClock(FrameCanvas& canvas, const RoundLook& look, const RoundClock& clock);
void drawStripWeather(FrameCanvas& canvas, const RoundLook& look, const RoundWeather& weather,
                      const char* time);
void drawStripPower(FrameCanvas& canvas, const RoundLook& look, const StripPower& page);
void drawStripAlert(FrameCanvas& canvas, const RoundAlert& alert);

/** What stands beside a screen of 240 x 240 points from now on. */
void stripBeside(const RoundLook& look, const RoundClock& clock);
/** A screen made for this glass stands in the canvas: show it. */
void stripShow();
}  // namespace uspmini
