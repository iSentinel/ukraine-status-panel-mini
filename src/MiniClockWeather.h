#pragma once
// Short weather on the clock screen (owner's request, 2026-12-17).
//
// While the main place has a fresh forecast, the date line of the clock
// screen also tells the temperature there:
//   "Чт 17.12.2026 · -3°C"
// The week day is shortened then, so the whole line still fits the
// screen in the usual 17 px font. Without a fresh forecast the line stays
// as before: "Четвер, 17.12.2026".
//
// A build with -D USP_MINI_CLOCK_WEATHER=0 leaves this out (smaller
// firmware); its clock screen shows only the date, as before.
//
// Only plain text work here, so the host tests can check it
// (tests/test_clock_weather.cpp).
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#ifdef ARDUINO
#include <Arduino.h>
#else
#define PROGMEM
#endif
#include "MiniRotation.h"   // shownDegrees()

#ifndef USP_MINI_CLOCK_WEATHER
#define USP_MINI_CLOCK_WEATHER 1
#endif

namespace uspmini {

// Short week day names, Sunday first (as in tm_wday): Ukrainian, Russian,
// English (two letters each: with three English letters the longest line,
// "Mon 28.12.2026 · -28°C", is wider than the screen's 228 points).
// Kept in flash memory, read with strncpy_P() on the panel.
static const char kShortWeekdays[3][7][8] PROGMEM = {
    {"Нд", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"},
    {"Вс", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"},
    {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"}};

// "No temperature to show": the date line stays as before.
constexpr int16_t kNoClockWeather = INT16_MIN;

// What the date line shows of the weather, as one number: the temperature
// in whole °C (rounded as on the weather screen), or kNoClockWeather
// without a fresh forecast or with a value that is not a number. The line
// is drawn again only when this number changes, so other updates (air
// quality, the second place, the same temperature again) do not touch it.
inline int16_t clockWeatherKey(bool fresh, float degrees) {
  // The forecast reader keeps -90..70 °C; anything else is not shown.
  if (!fresh || !(degrees >= -90.0f && degrees <= 70.0f)) return kNoClockWeather;
  return int16_t(shownDegrees(degrees));
}

// Date line with the temperature: `day` is the short week day, `date` the
// date as set in the web page, `degrees` whole °C from clockWeatherKey().
// The sign is always shown, as on the weather screen: "+5°C", "-3°C", "+0°C".
template <size_t N>
void dateWithWeather(char (&out)[N], const char* day, const char* date, int degrees) {
  // "\xC2\xB7" is the middle dot "·", "\xC2\xB0" the degree sign "°".
  snprintf(out, N, "%s %s \xC2\xB7 %+d\xC2\xB0" "C", day, date, degrees);
}

}  // namespace uspmini
