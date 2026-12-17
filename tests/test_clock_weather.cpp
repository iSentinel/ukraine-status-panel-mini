// Tries the short weather of the clock screen (src/MiniClockWeather.h) on a
// computer. Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_clock_weather.cpp -o /tmp/test_clock_weather
//   /tmp/test_clock_weather
//
// Checks how the date line with the temperature looks; which forecast
// values are shown and how they are rounded; that the line is drawn again
// only when what it shows changes (forecast came, became stale, came
// again, another temperature) and not for anything else; that the fonts
// have every character; and that every possible line (each week day in
// each language, each date format, each temperature -90..+70; all digits
// are equally wide) fits the screen in the usual 17 px font.
//
// Not checked here (the drawing code needs the panel): the row and the
// font on the real screen, the "time not synced" warning, the full
// repaint at midnight.
#include <cstdio>
#include <cmath>
#include <cstring>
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

// The look of the line.
static int lineText() {
  char line[48];
  int failed = 0;
  dateWithWeather(line, "Чт", "17.12.2026", -3);
  failed += check("line: week day, date, dot, temperature",
                  std::strcmp(line, "Чт 17.12.2026 · -3°C") == 0);
  dateWithWeather(line, "Mo", "17.12", 6);
  failed += check("line: plus sign, short date", std::strcmp(line, "Mo 17.12 · +6°C") == 0);
  dateWithWeather(line, "Пн", "17.12.26", 0);
  failed += check("line: zero has a plus sign", std::strcmp(line, "Пн 17.12.26 · +0°C") == 0);
  char small[12];
  dateWithWeather(small, "Пн", "17.12.2026", -30);
  failed += check("line: a small buffer is cut, not overrun", std::strlen(small) == 11);
  return failed;
}

// Which forecast values are shown, and how they are rounded.
static int shownValue() {
  int failed = 0;
  failed += check("value: rounded to whole degrees",
                  clockWeatherKey(true, -3.2f) == -3 && clockWeatherKey(true, 5.5f) == 6);
  failed += check("value: just below zero is 0, not -0", clockWeatherKey(true, -0.4f) == 0);
  failed += check("value: ends of the range are shown",
                  clockWeatherKey(true, -90.0f) == -90 && clockWeatherKey(true, 70.0f) == 70);
  failed += check("value: no fresh forecast, nothing shown",
                  clockWeatherKey(false, 5.0f) == kNoClockWeather);
  failed += check("value: out of range is not shown",
                  clockWeatherKey(true, -90.5f) == kNoClockWeather &&
                      clockWeatherKey(true, 70.5f) == kNoClockWeather);
  failed += check("value: not a number is not shown",
                  clockWeatherKey(true, NAN) == kNoClockWeather &&
                      clockWeatherKey(true, INFINITY) == kNoClockWeather &&
                      clockWeatherKey(true, -INFINITY) == kNoClockWeather);
  return failed;
}

// The panel draws the line again when the number from clockWeatherKey()
// differs from the one drawn last. Counts the redraws over a list of
// {fresh, temperature} states, starting with nothing shown.
struct Forecast { bool fresh; float degrees; };
template <size_t N>
static int redraws(const Forecast (&states)[N]) {
  int count = 0;
  int16_t last = kNoClockWeather;
  for (const Forecast& f : states) {
    const int16_t now = clockWeatherKey(f.fresh, f.degrees);
    if (now != last) ++count;
    last = now;
  }
  return count;
}

static int redrawRules() {
  int failed = 0;
  // Forecast comes, becomes stale (the old value stays in memory), comes again.
  const Forecast staleAndBack[] = {{true, 4.0f}, {false, 4.0f}, {true, 4.0f}};
  failed += check("redraw: fresh, stale, fresh again: three times", redraws(staleAndBack) == 3);
  // Updates that do not change the shown temperature (air quality, the
  // second place, a new download with nearly the same value).
  const Forecast same[] = {{true, 4.0f}, {true, 4.0f}, {true, 4.3f}, {true, 3.6f}};
  failed += check("redraw: same shown temperature: only once", redraws(same) == 1);
  // The main place changes: its forecast is not fresh until the new one
  // comes, then the new temperature is shown.
  const Forecast place[] = {{true, 4.0f}, {false, 4.0f}, {true, -11.0f}};
  failed += check("redraw: another main place: three times", redraws(place) == 3);
  // Weather never downloaded (no place set): the line stays as before.
  const Forecast none[] = {{false, 0.0f}, {false, 0.0f}};
  failed += check("redraw: no forecast at all: never", redraws(none) == 0);
  return failed;
}

// Widest line over every week day (three languages) and every temperature
// -90..+70 in the date format `format`. All digits are equally wide
// (checked in lineWidth()), so one date stands for every date.
static int widestLine(uint8_t format, bool& letters) {
  int widest = 0;
  char date[16];
  formatDate(date, format, 28, 12, 2026);
  for (const auto& language : kShortWeekdays)
    for (const char* day : language)
      for (int degrees = -90; degrees <= 70; ++degrees) {
        char line[48];
        dateWithWeather(line, day, date, degrees);
        letters = letters && hasAll(kSmoothText, line) && hasAll(kSmoothSmall, line);
        const int width = textWidth(kSmoothText, line);
        if (width > widest) widest = width;
      }
  return widest;
}

// Every possible line fits in the 17 px font.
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
  failed += check("width: both fonts have every character", letters);
  return failed;
}

int main() {
  const int failed = lineText() + shownValue() + redrawRules() + lineWidth();
  std::printf("%s\n", failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
