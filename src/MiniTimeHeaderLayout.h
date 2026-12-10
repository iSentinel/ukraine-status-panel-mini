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
static_assert(kStatusDotX-kStatusDotR>kPanelIPClearWidth,"The dots must not overlap the IP");
static_assert(kTimeSecondClearY+kTimeSecondClearHeight<=200,
              "The second clock must stay above the alert footer");
}
