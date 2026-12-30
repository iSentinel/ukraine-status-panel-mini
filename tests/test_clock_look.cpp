// Tries the clock screen colours and the place of the seconds
// (src/MiniClockLook.h, src/MiniTimeHeaderLayout.h) on a computer. Build and
// run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_clock_look.cpp -o /tmp/test_clock_look
//   /tmp/test_clock_look
//
// Checks the contrast maths against known values, that hard to read
// colours are refused, where the seconds go in each layout, that the font
// numbers in MiniTimeHeaderLayout.h match the real fonts, and that a
// changed colour is noticed (so the screen is drawn again).
#include <cstdio>
#include <cstring>
#include "MiniClockDigits.h"
#include "MiniClockLook.h"
#include "MiniSmoothFont.h"
#include "MiniTimeHeaderLayout.h"

using namespace uspmini;

// Prints one check and gives 1 when it failed.
static int check(const char* name, bool ok) {
  std::printf("%-48s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

// True when `value` is within `slack` of `want`.
static bool near(uint32_t value, uint32_t want, uint32_t slack) {
  return value + slack >= want && value <= want + slack;
}

// Contrast values from the WCAG formula: white/black 21:1, white on
// grey #777777 4.64:1 (4.48:1 before the screen's 5-6-5 bit rounding),
// pure red on black 5.25:1.
static int contrastMaths() {
  const uint16_t white = rgb565(0xFFFFFF), black = rgb565(0x000000);
  int failed = 0;
  failed += check("rgb565: white, black, red", white == 0xFFFF && black == 0 &&
                                                   rgb565(0xFF0000) == 0xF800);
  failed += check("contrast white/black is 21:1", contrastX100(white, black) == 2100);
  failed += check("contrast is the same both ways",
                  contrastX100(white, black) == contrastX100(black, white));
  failed += check("contrast of a colour with itself is 1:1", contrastX100(white, white) == 100);
  failed += check("white on grey #777777 about 4.6:1",
                  near(contrastX100(white, rgb565(0x777777)), 464, 5));
  failed += check("pure red on black about 5.25:1",
                  near(contrastX100(rgb565(0xFF0000), black), 525, 10));
  return failed;
}

// Dark blue on the usual dark background is refused; light colours pass.
static int readableColours() {
  const uint16_t usualBg = 0x0842;   // MiniMode.cpp base()
  int failed = 0;
  failed += check("dark blue text on dark background refused",
                  !readable(rgb565(0x101030), usualBg, false));
  failed += check("amber text on dark background accepted",
                  readable(rgb565(0xFFB000), usualBg, false));
  failed += check("large text needs less contrast",
                  readable(rgb565(0x707070), usualBg, true) &&
                      !readable(rgb565(0x707070), usualBg, false));
  failed += check("digits, colon, seconds are large text",
                  largeRole(ClockRole::Digits) && largeRole(ClockRole::Colon) &&
                      largeRole(ClockRole::Seconds) && !largeRole(ClockRole::Date));
  return failed;
}

// The font numbers used for the layout match the real fonts.
static int fontNumbers() {
  int failed = 0;
  failed += check("56 px font letter rows match",
                  kSmoothClock.inkTop == kClockInkTop && kSmoothClock.inkBottom == kClockInkBottom);
  failed += check("24 px font letter rows match",
                  kSmoothMid.inkTop == kMidInkTop && kSmoothMid.inkBottom == kMidInkBottom);
  return failed;
}

// Where HH:MM and the seconds go for each choice and layout.
static int secondsPlaces() {
  int failed = 0;
  const auto usualAlone = clockPlace(kTimeAlone, SecondsPosition::Usual);
  failed += check("usual, no second clock: seconds under a huge clock",
                  usualAlone.huge && usualAlone.clockTop == kTimeAlone.clockTop &&
                      usualAlone.secondsTop == kTimeAlone.secondsTop);
  const auto usualTwo = clockPlace(kTimeWithSecondClock, SecondsPosition::Usual);
  failed += check("usual, second clock: as in 0.5.2",
                  !usualTwo.huge && usualTwo.clockTop == kTimeClockTop &&
                      usualTwo.secondsTop == kTimeSecondsTop);
  const auto upper = clockPlace(kTimeAlone, SecondsPosition::UpperRight);
  failed += check("upper right: letter tops level",
                  !upper.huge && upper.clockTop + kClockInkTop == upper.secondsTop + kMidInkTop);
  const auto lower = clockPlace(kTimeWithSecondClock, SecondsPosition::LowerRight);
  failed += check("lower right: letter bottoms level",
                  lower.clockTop + kClockInkBottom == lower.secondsTop + kMidInkBottom);
  failed += check("seconds position 0..2 only",
                  validSecondsPosition(0) && validSecondsPosition(2) &&
                      !validSecondsPosition(3) && !validSecondsPosition(-1));
  return failed;
}

// A changed colour or seconds place gives another key.
static int lookKey() {
  uint32_t colors[kClockRoleCount];
  for (uint32_t& c : colors) c = kNoOwnColor;
  const uint32_t first = clockLookKey(0, 0, colors);
  colors[3] = 0xFFB000;
  const uint32_t coloured = clockLookKey(0, 0, colors);
  int failed = 0;
  failed += check("key changes with a colour", first != coloured);
  failed += check("key changes with the seconds place", coloured != clockLookKey(0, 1, colors));
  failed += check("key is the same for the same look", coloured == clockLookKey(0, 0, colors));
  return failed;
}

static int clockDigits() {
  char pair[3], hm[6], ss[4], expected[9];
  for (unsigned i = 0; i < 100; ++i) {
    writeClockPair(pair, i);
    std::snprintf(expected, sizeof(expected), "%02u", i);
    if (std::memcmp(pair, expected, sizeof(pair))) return check("two digits", false);
  }
  for (unsigned minutes = 0; minutes <= 2880; ++minutes) {
    writePowerTime(hm, minutes);
    std::snprintf(expected, sizeof(expected), "%02u:%02u", minutes / 60, minutes % 60);
    if (std::memcmp(hm, expected, sizeof(hm))) return check("two-day plan time", false);
  }
  tm now{};
  for (int i = 0; i < 86400; ++i) {
    now.tm_hour = i / 3600;
    now.tm_min = i / 60 % 60;
    now.tm_sec = i % 60;
    writeClockParts(hm, ss, now);
    std::snprintf(expected, sizeof(expected), "%02d:%02d:%02d", i / 3600, i / 60 % 60, i % 60);
    if (hm[5] || std::memcmp(hm, expected, 5) || std::memcmp(ss, expected + 5, sizeof(ss)))
      return check("clock display for every second", false);
  }
  return check("two-digit fields, two-day countdown and every second of the day", true);
}

int main() {
  const int failed = contrastMaths() + readableColours() + fontNumbers() +
                     secondsPlaces() + lookKey() + clockDigits();
  std::printf("%s\n", failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
