// Tries the short weather of the clock screen (src/MiniClockWeather.h) on a
// computer. Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_clock_weather.cpp -o /tmp/test_clock_weather
//   /tmp/test_clock_weather
//
// Checks how the date line with the temperature looks, how the
// temperature is rounded, that the fonts have every character of it, and
// that the longest such line still fits the screen in the usual 17 px font
// (otherwise the panel would switch to the smaller font).
#include <cstdio>
#include <cstring>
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

// The look of the line and the rounding of the temperature.
static int lineText() {
  char line[48];
  int failed = 0;
  dateWithWeather(line, "Чт", "17.12.2026", -3.2f);
  failed += check("line: week day, date, dot, temperature",
                  std::strcmp(line, "Чт 17.12.2026 · -3°C") == 0);
  dateWithWeather(line, "Mon", "17.12", 5.5f);
  failed += check("line: plus sign, rounded up, short date",
                  std::strcmp(line, "Mon 17.12 · +6°C") == 0);
  dateWithWeather(line, "Пн", "17.12.26", -0.4f);
  failed += check("line: just below zero shows +0, not -0",
                  std::strcmp(line, "Пн 17.12.26 · +0°C") == 0);
  char small[12];
  dateWithWeather(small, "Пн", "17.12.2026", -30.0f);
  failed += check("line: a small buffer is cut, not overrun", std::strlen(small) == 11);
  return failed;
}

// Every short week day in every language, with the longest date and a
// three-character temperature, fits in the 17 px font.
static int lineWidth() {
  int failed = 0, widest = 0;
  bool letters = true;
  for (const auto& language : kShortWeekdays)
    for (const char* day : language) {
      char line[48];
      dateWithWeather(line, day, "28.12.2026", -28.0f);
      letters = letters && hasAll(kSmoothText, line) && hasAll(kSmoothSmall, line);
      const int width = textWidth(kSmoothText, line);
      if (width > widest) widest = width;
    }
  std::printf("widest line: %d of %d points\n", widest, kLineRoom);
  failed += check("width: both fonts have every character", letters);
  failed += check("width: the longest line fits the 17 px font", widest <= kLineRoom);
  return failed;
}

int main() {
  const int failed = lineText() + lineWidth();
  std::printf("%s\n", failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
