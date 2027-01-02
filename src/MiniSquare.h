#pragma once
// The screens made for the square 480 x 480 glass (build flag
// USP_SQUARE_SCREEN): the main screen, the alert, the power cuts, the
// weather, the alert map, the clock at night and the battery. Every other
// screen is made for 240 x 240 points and is enlarged (MiniGlass.h).
//
// Here is only how they look. MiniSquareView.h fills the structures with
// the data and the words; many of them are the ones of the round screens
// (MiniRound.h). An empty text is not drawn.
//
// All the screens have a black background, because black points of an AMOLED
// are switched off, and one place for the state of the alert: the line at
// the bottom.
#include <stdint.h>
#include "FrameCanvas.h"
#include "MiniBattery.h"
#include "MiniRound.h"
#include "MiniPixelShift.h"
#include "MiniSquareMap.h"
#include "MiniSquareParts.h"

namespace uspmini {

/** Colours that mean something: the same in every theme. */
struct SquareInks {
  uint16_t good, cut, cold, sun;
};
SquareInks squareInks();

/** The main screen: the time, the weather and the power. */
struct SquareHome {
  RoundClock clock;
  RoundWeather weather;
  RoundPower power;
  BatteryLook battery;
  bool wifi = false;
  char range[48] = "";    // "вдень -1  вночі -6"
  char change[48] = "";   // "увімкнуть о 16:30"
};

/** The words of the power screen that the main screen does not have. */
struct SquarePower {
  RoundPower power;
  const PowerDay* tomorrow = nullptr;   // nullptr: no plan yet
  char change[32] = "";                 // "увімкнуть"
  char at[16] = "";                     // "о 16:30"
  char names[2][24] = {};               // "Сьогодні", "Завтра"
  char totals[2][40] = {};              // "без світла 13 год"
};

struct SquareWeather {
  RoundWeather weather;
  char time[6] = "--:--";
  Condition days[3] = {};
};

/** The alert. In its first minute the whole glass has its colour; later
 *  only the edge has it, and the map shows where the threats are. After
 *  some minutes the edge is a thin line, and only the letters are bright. */
struct SquareAlert {
  RoundAlert alert;
  bool first = true;
  bool rests = false;   // a long alert: as few bright points as possible
  const SquareMap* map = nullptr;   // nullptr: no map to show
};

struct SquareMapPage {
  SquareMap map;
  char title[24] = "", time[6] = "--:--", count[4] = "", age[48] = "";
  char areas[2][24] = {};      // "областей", "з тривогою"
  bool old = false;            // the levels may have changed
  struct Legend { uint8_t kind; char word[24]; } legend[4] = {};
  uint8_t legendCount = 0;
};

struct SquareBatteryPage {
  BatteryLook battery;
  const BatteryDay* day = nullptr;
  char title[24] = "", time[6] = "--:--", state[48] = "";
  struct Fact { char value[24], label[32]; } facts[2] = {};   // time left, voltage
  char chart[32] = "", from[24] = "", now[16] = "";
};

void drawSquareHome(FrameCanvas& canvas, const RoundLook& look, const SquareHome& home);
void drawSquarePower(FrameCanvas& canvas, const RoundLook& look, const SquarePower& page);
void drawSquareWeather(FrameCanvas& canvas, const RoundLook& look, const SquareWeather& page);
void drawSquareAlert(FrameCanvas& canvas, const SquareAlert& page);
void drawSquareMapPage(FrameCanvas& canvas, const RoundLook& look, const SquareMapPage& page);
void drawSquareBattery(FrameCanvas& canvas, const RoundLook& look, const SquareBatteryPage& page);
/** The clock at night: few dim points, each minute at another place. */
void drawSquareNight(FrameCanvas& canvas, const RoundLook& look, const RoundClock& clock, NightPlace at);

/** The state of the alert, on the line at the bottom of every screen. */
void squareState(FrameCanvas& canvas, const RoundLook& look);
}  // namespace uspmini
