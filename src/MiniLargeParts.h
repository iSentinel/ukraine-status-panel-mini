#pragma once
// What the screens of all boards with a large glass share (build flag
// USP_FRAME_CANVAS): the round ones (MiniRound.h) and the square ones
// (MiniSquare.h).
#include <stdint.h>
#include "FrameCanvas.h"
#include "MiniWeatherCodes.h"

namespace uspmini {

/** What all the large screens share. */
struct RoundLook {
  uint16_t back = 0, ink = 0, muted = 0, tile = 0, accent = 0;
  // The air alert: the ring at the edge and two lines at the bottom.
  uint16_t ring = 0, state = 0;   // colours of the ring and of `word`
  bool wide = false;              // a wider ring: an alert is on
  bool quiet = false;             // square glass: no news for minutes, the line gets dim
  char word[72] = "";             // "Тривоги немає"
  char more[80] = "";             // above it: the place, the curfew
  uint16_t dots[5] = {};          // colours of the status dots shown
  uint8_t dotCount = 0;
};

/** The weather in a picture of `size` points around (x, y). */
void weatherPicture(FrameCanvas& c, const RoundLook& look, float x, float y, float size,
                    Condition weather);

/** "ТРИВОГИ НЕМАЄ" to "Тривоги немає": small letters after the first one,
 *  but not in "°C". */
void sentenceCase(char* text);

}  // namespace uspmini
