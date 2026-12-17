// Tries the short weather of the clock screen (src/MiniClockWeather.h) on a
// computer. Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_clock_weather.cpp -o /tmp/test_clock_weather
//   /tmp/test_clock_weather
//
// Checks the temperature text; which forecast values are shown and how
// they are rounded; which picture goes with which weather code and that
// every picture has something to show; that the line is drawn again only
// when what it shows changes (forecast came, became stale, came again,
// another temperature or picture) and not for anything else; that the
// fonts have every character; and that every possible line (each week day
// in each language, each date format, each temperature -90..+70; all
// digits are equally wide) fits the screen in the usual 17 px font.
//
// Not checked here (the drawing code needs the panel): the row, the font
// and the picture on the real screen, the "time not synced" warning, the
// full repaint at midnight.
#include <cstdio>
#include <cmath>
#include <cstring>
#include <string>
#include "MiniClockDisplay.h"   // formatDate()
#include "MiniClockWeather.h"
#include "MiniFont.h"
#include "MiniSmoothFont.h"

using namespace uspmini;

// Room for one line of the clock screen, as in fitCentered() (MiniMode.cpp).
constexpr int kLineRoom = 228;

// Prints one check and gives 1 when it failed.
static int check(const char* name, bool ok) {
  std::printf("%-52s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

// True when `font` has a picture for the character `cp`.
static bool hasGlyph(const SmoothFont& font, uint16_t cp) {
  for (uint16_t i = 0; i < font.count; ++i)
    if (font.glyphs[i].cp == cp) return true;
  return false;
}

// True when `font` has every character of `text`.
static bool hasAll(const SmoothFont& font, const char* text) {
  while (*text)
    if (!hasGlyph(font, nextGlyph(text))) return false;
  return true;
}

// Width of `text` in points, the way smoothWidth() in MiniSmoothText.cpp
// counts it: the sum of the characters' advances.
static int textWidth(const SmoothFont& font, const char* text) {
  int width = 0;
  while (*text) {
    const uint16_t cp = nextGlyph(text);
    for (uint16_t i = 0; i < font.count; ++i)
      if (font.glyphs[i].cp == cp) width += font.glyphs[i].advance;
  }
  return width;
}

// The temperature text.
static int degreesText() {
  char text[12];
  int failed = 0;
  clockDegreesText(text, -3);
  failed += check("text: minus sign", std::strcmp(text, "-3°C") == 0);
  clockDegreesText(text, 6);
  failed += check("text: plus sign", std::strcmp(text, "+6°C") == 0);
  clockDegreesText(text, 0);
  failed += check("text: zero has a plus sign", std::strcmp(text, "+0°C") == 0);
  clockDegreesText(text, -90);
  failed += check("text: the longest one", std::strcmp(text, "-90°C") == 0);
  return failed;
}

// Which forecast values are shown, and how they are rounded.
static int shownValue() {
  int failed = 0;
  failed += check("value: rounded to whole degrees",
                  clockWeather(true, -3.2f, 0).degrees == -3 &&
                      clockWeather(true, 5.5f, 0).degrees == 6);
  failed += check("value: just below zero is 0", clockWeather(true, -0.4f, 0).degrees == 0);
  failed += check("value: ends of the range are shown",
                  clockWeather(true, -90.0f, 0).degrees == -90 &&
                      clockWeather(true, 70.0f, 0).degrees == 70);
  failed += check("value: no fresh forecast, nothing shown", !clockWeather(false, 5.0f, 0).shown);
  failed += check("value: out of range is not shown",
                  !clockWeather(true, -90.5f, 0).shown && !clockWeather(true, 70.5f, 0).shown);
  failed += check("value: not a number is not shown",
                  !clockWeather(true, NAN, 0).shown && !clockWeather(true, INFINITY, 0).shown &&
                      !clockWeather(true, -INFINITY, 0).shown);
  return failed;
}

// The pictures: the right one for a weather code, none for an unknown
// code, and no empty or nearly empty picture in the table.
static int pictures() {
  int failed = 0;
  failed += check("picture: clear sky, rain, snow by weather code",
                  clockWeather(true, 1.0f, 0).icon == Condition::Clear &&
                      clockWeather(true, 1.0f, 61).icon == Condition::Rain &&
                      clockWeather(true, 1.0f, 71).icon == Condition::Snow);
  failed += check("picture: an unknown code has none, the temperature stays",
                  clockWeather(true, 1.0f, 200).icon == Condition::Unknown &&
                      clockWeather(true, 1.0f, 200).shown);
  failed += check("picture: one for each weather before Unknown",
                  sizeof(kClockIcons) / sizeof(kClockIcons[0]) == size_t(Condition::Unknown));
  bool drawn = true;
  for (const auto& icon : kClockIcons) {
    int points = 0;
    for (uint16_t row : icon) points += __builtin_popcount(row);
    drawn = drawn && points >= 30;
  }
  failed += check("picture: each has at least 30 points", drawn);
  // clockIconRow() is what the panel draws from: it gives the table's rows
  // and nothing outside the table.
  bool rows = true;
  for (int icon = 0; icon < int(Condition::Unknown); ++icon)
    for (int row = 0; row < kClockIconSize; ++row)
      rows = rows && clockIconRow(Condition(icon), row) == kClockIcons[icon][row];
  failed += check("picture: rows are read as they are in the table", rows);
  failed += check("picture: no row outside a picture",
                  clockIconRow(Condition::Unknown, 0) == 0 &&
                      clockIconRow(Condition::Rain, -1) == 0 &&
                      clockIconRow(Condition::Rain, kClockIconSize) == 0);
  failed += check("room: no picture takes less room",
                  clockIconRoom(Condition::Unknown) < clockIconRoom(Condition::Rain));
  return failed;
}

// The panel draws the line again when clockWeather() differs from what
// was drawn last. Counts the redraws over a list of forecast states,
// starting with nothing shown.
struct Forecast { bool fresh; float degrees; uint8_t code; };
template <size_t N>
static int redraws(const Forecast (&states)[N]) {
  int count = 0;
  ClockWeather last;
  for (const Forecast& f : states) {
    const ClockWeather now = clockWeather(f.fresh, f.degrees, f.code);
    if (now != last) ++count;
    last = now;
  }
  return count;
}

static int redrawRules() {
  int failed = 0;
  // Forecast comes, becomes stale (the old value stays in memory), comes again.
  const Forecast staleAndBack[] = {{true, 4.0f, 3}, {false, 4.0f, 3}, {true, 4.0f, 3}};
  failed += check("redraw: fresh, stale, fresh again: three times", redraws(staleAndBack) == 3);
  // Updates that do not change what is shown (air quality, the second
  // place, a new download with nearly the same temperature, another code
  // with the same picture: 61 and 63 are both rain).
  const Forecast same[] = {{true, 4.0f, 61}, {true, 4.0f, 61}, {true, 4.3f, 61}, {true, 3.6f, 63}};
  failed += check("redraw: same temperature and picture: only once", redraws(same) == 1);
  // Same temperature, the rain turns to snow.
  const Forecast picture[] = {{true, 0.0f, 61}, {true, 0.0f, 71}};
  failed += check("redraw: another picture: twice", redraws(picture) == 2);
  // The main place changes: its forecast is not fresh until the new one
  // comes, then the new weather is shown.
  const Forecast place[] = {{true, 4.0f, 3}, {false, 4.0f, 3}, {true, -11.0f, 71}};
  failed += check("redraw: another main place: three times", redraws(place) == 3);
  // Weather never downloaded (no place set): the line stays as before.
  const Forecast none[] = {{false, 0.0f, 0}, {false, 0.0f, 0}};
  failed += check("redraw: no forecast at all: never", redraws(none) == 0);
  return failed;
}

// Widest line (date, picture with its spaces, temperature) over every
// week day (three languages) and every temperature -90..+70 in the date
// format `format`. All digits are equally wide (checked in lineWidth()),
// so one date stands for every date.
static int widestLine(uint8_t format, bool& letters) {
  int widest = 0;
  char date[16];
  formatDate(date, format, 28, 12, 2026);
  for (const auto& language : kShortWeekdays)
    for (const char* day : language)
      for (int degrees = -90; degrees <= 70; ++degrees) {
        // Week day, space, date: as dayAndDate() in MiniMode.cpp.
        const std::string joined = std::string(day) + " " + date;
        const char* left = joined.c_str();
        char right[12];
        clockDegreesText(right, degrees);
        letters = letters && hasAll(kSmoothText, left) && hasAll(kSmoothText, right);
        const int width = textWidth(kSmoothText, left) + clockIconRoom(Condition::Rain) +
                          textWidth(kSmoothText, right);
        if (width > widest) widest = width;
      }
  return widest;
}

// Every possible line fits in the 17 px font, and the picture fits the
// rows of that font.
static int lineWidth() {
  int failed = 0;
  bool letters = true, sameDigits = true;
  // All digits have the same width, so the date itself does not matter.
  for (char digit = '0'; digit <= '9'; ++digit) {
    const char one[2] = {digit, 0};
    sameDigits = sameDigits && textWidth(kSmoothText, one) == textWidth(kSmoothText, "0");
  }
  failed += check("width: all digits are equally wide", sameDigits);
  for (uint8_t format = 0; format <= 2; ++format) {
    const int widest = widestLine(format, letters);
    std::printf("date format %u: widest line %d of %d points\n", unsigned(format), widest, kLineRoom);
    failed += check("width: every line fits the 17 px font", widest <= kLineRoom);
  }
  failed += check("width: the font has every character", letters);
  failed += check("height: the picture fits the rows of the font",
                  kClockIconSize <= kSmoothText.lineHeight);
  return failed;
}

int main() {
  const int failed = degreesText() + shownValue() + pictures() + redrawRules() + lineWidth();
  std::printf("%s\n", failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
