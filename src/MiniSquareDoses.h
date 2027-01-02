#pragma once
// The reminder of medicines on the square glass (build flag
// USP_SQUARE_SCREEN): every dose with a box to tick, and two buttons.
//
// Here is only how it looks. The places of the parts are in
// MiniDoseTouch.h; MiniDoseTouchView.h fills in the data and the words.
#include "FrameCanvas.h"
#include "MiniDoseTouch.h"
#include "MiniLargeParts.h"

namespace uspmini {
struct SquareDoses {
  char title[40] = "", time[24] = "";   // "08:31", "+2 · 08:31" when more doses wait
  struct Row {
    char name[2 * kMedTextBytes], note[100];   // the dose, or what was answered
    char at[6];
    bool taken, answered, failed;
  } rows[kDoseRows] = {};
  int count = 0;
  char later[24] = "", skip[24] = "";
};

void drawSquareDoses(FrameCanvas& canvas, const RoundLook& look, const SquareDoses& page);
}  // namespace uspmini
