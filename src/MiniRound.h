#pragma once
// The screens made for a round glass of 360 x 360 points (build flag
// USP_ROUND_SCREEN): the clock with digits or with hands, the air alert, the
// weather and the power cuts. Every other screen stays 240 x 240 points, in
// the middle of the glass.
//
// Here is only how they look. MiniRoundView.h fills these structures with
// the data and the words, in the language of the owner. An empty text is
// not drawn.
#include <stdint.h>
#include "FrameCanvas.h"
#include "MiniPowerPlan.h"
#include "MiniWeatherCodes.h"

namespace uspmini {

/** What all the round screens share. */
struct RoundLook {
  uint16_t back = 0, ink = 0, muted = 0, tile = 0, accent = 0;
  // The air alert: the ring at the edge and two lines at the bottom.
  uint16_t ring = 0, state = 0;   // colours of the ring and of `word`
  bool wide = false;              // a wider ring: an alert is on
  char word[72] = "";             // "Тривоги немає"
  char more[80] = "";             // above it: the place, the curfew
  uint16_t dots[5] = {};          // colours of the status dots shown
  uint8_t dotCount = 0;
};

/** The clock, with digits or with hands. */
struct RoundClock {
  char time[6] = "--:--";
  int hour = -1, minute = -1;   // -1: the time is not known
  int second = -1;              // -1: no seconds are shown
  char city[80] = "", date[48] = "", degrees[12] = "", secondClock[64] = "", address[20] = "";
  char update[40] = "";   // a newer firmware, shown when there is no second clock
  Condition icon = Condition::Unknown;
  uint16_t digits = 0, colon = 0, seconds = 0, cityInk = 0, dateInk = 0, secondInk = 0;
};

/** The air alert. The rows of text stand in a band across the screen. */
struct RoundAlert {
  uint16_t back = 0, card = 0, ink = 0;   // ink: on the band
  uint16_t light = 0, warning = 0;        // of the texts outside the band
  char time[6] = "--:--";
  char title[48] = "";
  char rows[4][80] = {};      // the kind of the threat, its place
  uint8_t rowCount = 0;
  char duration[16] = "", call[48] = "", stale[48] = "";
};

/** One text of the weather details, in its own colour. */
struct RoundDetail {
  char text[56] = "";
  uint16_t color = 0;
};
/** The weather. */
struct RoundWeather {
  char city[80] = "", degrees[8] = "", word[48] = "";
  uint16_t degreesInk = 0, wordInk = 0;
  Condition icon = Condition::Unknown;
  int sunrise = -1, sunset = -1, now = -1;   // minutes of the day, -1: not known
  RoundDetail details[4];
  uint8_t detailCount = 0;
  struct Tile { char date[8], high[8], low[8]; } days[3] = {};
  uint8_t dayCount = 0;
};

/** The power cuts of today on a dial of 24 hours, midnight at the top. */
struct RoundPower {
  const PowerDay* plan = nullptr;   // nullptr: no plan to show
  uint16_t colors[4] = {};          // by PowerSlot
  char title[48] = "", word[72] = "", left[6] = "", until[32] = "", time[6] = "--:--";
  uint16_t wordInk = 0;
  int now = -1;                     // minute of the day, -1: no mark
};

/** "ТРИВОГИ НЕМАЄ" to "Тривоги немає": small letters after the first one,
 *  but not in "°C". */
void sentenceCase(char* text);

void drawRoundClock(FrameCanvas& canvas, const RoundLook& look, const RoundClock& clock);
void drawRoundHands(FrameCanvas& canvas, const RoundLook& look, const RoundClock& clock);
void drawRoundAlert(FrameCanvas& canvas, const RoundAlert& alert);
void drawRoundWeather(FrameCanvas& canvas, const RoundLook& look, const RoundWeather& weather);
void drawRoundPower(FrameCanvas& canvas, const RoundLook& look, const RoundPower& power);

}  // namespace uspmini
