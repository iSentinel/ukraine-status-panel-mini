#pragma once
// Layout of the clock screen, 240 x 240. The area from y=200 down belongs to
// the shared air alert footer. "Top" values are the top of a text cell of the
// smooth fonts (MiniSmoothFont.h); the letters themselves start a few rows
// lower (the font's inkTop).
//   y   9..17   panel IP address (left) and status dots (right)
//   y  23..38   main city name (small font)
//   y  44..87   large clock HH:MM, seconds in a smaller font on the right
//   y 104       thin line
//   y 112..132  week day and date
//   y 152..176  second clock: city name (small) and its time (only when set)
// Without a second clock the screen has more room (kTimeAlone): a larger
// city name around y=46, a larger HH:MM (digits y 69..121), the seconds
// under it around y=141, the line at y=157 and the date around y=178.
// With the seconds set to the right (upper or lower) the larger layout
// uses the 56 px clock font instead, so HH:MM and :SS fit side by side.
#include "MiniClockLook.h"
namespace uspmini {
constexpr int kPanelIPX=10;            // IP address, built-in font size 1
constexpr int kPanelIPY=9;
constexpr int kPanelIPClearY=4;        // area cleared before the IP is drawn
constexpr int kPanelIPClearHeight=18;
constexpr int kPanelIPClearWidth=170;  // from x=0, stops before the status dots
constexpr int kStatusDotX=182;         // first of the status dots (up to five)
constexpr int kStatusDotStep=12;       // the fifth dot ends at x=234, clear of the 4-point screen edge
constexpr int kStatusDotY=13;          // centre row of the dots
constexpr int kStatusDotR=4;
constexpr int kTimeCityTop=22;         // main city name
constexpr int kTimeClockTop=34;        // HH:MM, 56 px font
constexpr int kTimeSecondsTop=64;      // :SS, 24 px font, same bottom line as HH:MM
constexpr int kTimeLongClockTop=44;    // HH:MM:SS in one 38 px font
constexpr int kTimeRuleY=104;          // line between clock and date
constexpr int kTimeDateTop=112;        // week day and date, 17 px font
constexpr int kTimeSecondClearY=152;   // area cleared before the second clock
constexpr int kTimeSecondClearHeight=26;
constexpr int kTimeSecondTimeTop=150;  // second clock time, 24 px font
constexpr int kTimeSecondLabelTop=157; // its city name, 13 px font
// Rows of the parts of the clock screen. "Mid" values are the middle row of
// the letters (the text is centred on it), "Top" values the top of a text
// cell, as above.
struct TimeLayout {
  bool large;        // larger city name and clock, seconds under the clock
  int cityMid;       // main city name
  int clockTop;      // HH:MM
  int secondsTop;    // seconds (time format 2)
  int longClockTop;  // HH:MM:SS in one font (time format 1)
  int ruleY;         // line between clock and date
  int dateTop;       // week day and date
};
// With a second clock: the rows listed above (city name in the small font).
constexpr TimeLayout kTimeWithSecondClock={false,kTimeCityTop+8,kTimeClockTop,kTimeSecondsTop,
                                           kTimeLongClockTop,kTimeRuleY,kTimeDateTop};
// Without a second clock: everything larger and lower, centred in y 24..200.
constexpr TimeLayout kTimeAlone={true,46,56,127,74,157,168};
// Rows of the letters of the clock fonts, counted from the top of a text
// cell (MiniSmoothFont.h; tests/test_clock_look.cpp checks that they match).
constexpr int kClockInkTop=10;         // 56 px font (HH:MM)
constexpr int kClockInkBottom=53;
constexpr int kMidInkTop=5;            // 24 px font (seconds)
constexpr int kMidInkBottom=23;
// Larger layout, seconds on the right: top of HH:MM. The digits (y 88..130)
// sit in the middle of the room the larger clock and its seconds take.
constexpr int kTimeAloneSideClockTop=78;
// Where HH:MM and the compact seconds (time format 2) go.
struct ClockPlace {
  bool huge;       // the largest font for HH:MM, seconds centred under it
  int clockTop;    // top of the HH:MM cells
  int secondsTop;  // top of the seconds cells
};
constexpr ClockPlace clockPlace(const TimeLayout& at,SecondsPosition where) {
  // As before: under a larger clock, or on the right with the same bottom.
  if(where==SecondsPosition::Usual)
    return at.large?ClockPlace{true,at.clockTop,at.secondsTop}
                   :ClockPlace{false,at.clockTop,at.clockTop+kClockInkBottom-kMidInkBottom};
  const int top=at.large?kTimeAloneSideClockTop:at.clockTop;
  // Upper right: tops of the letters level; lower right: bottoms level.
  return ClockPlace{false,top,where==SecondsPosition::UpperRight?top+kClockInkTop-kMidInkTop
                                                                :top+kClockInkBottom-kMidInkBottom};
}
static_assert(kTimeClockTop+kClockInkBottom-kMidInkBottom==kTimeSecondsTop,
              "The usual seconds keep their place");
static_assert(kTimeAloneSideClockTop+kClockInkBottom<kTimeAlone.ruleY,
              "The clock must stay above the line");
static_assert(kStatusDotX-kStatusDotR>kPanelIPClearWidth,"The dots must not overlap the IP");
static_assert(kTimeSecondClearY+kTimeSecondClearHeight<=200,
              "The second clock must stay above the alert footer");
}
