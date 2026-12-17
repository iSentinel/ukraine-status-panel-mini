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
// English. Kept in flash memory, read with strncpy_P() on the panel.
static const char kShortWeekdays[3][7][8] PROGMEM = {
    {"Нд", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"},
    {"Вс", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"},
    {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"}};

// Date line with the temperature: `day` is the short week day, `date` the
// date as set in the web page, `degrees` the temperature in °C. The
// temperature is rounded to whole degrees, with its sign, as on the
// weather screen ("+5°C", "-3°C", "+0°C").
template <size_t N>
void dateWithWeather(char (&out)[N], const char* day, const char* date, float degrees) {
  // "\xC2\xB7" is the middle dot "·", "\xC2\xB0" the degree sign "°".
  snprintf(out, N, "%s %s \xC2\xB7 %+.0f\xC2\xB0" "C", day, date, shownDegrees(degrees));
}

}  // namespace uspmini
