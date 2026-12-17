#pragma once
// Short weather on the clock screen (owner's request, 2026-12-17).
//
// While the main place has a fresh forecast, the date line of the clock
// screen also shows a small weather picture and the temperature there:
//   "Чт 17.12.2026 [picture] -3°C"
// The week day is shortened then, so the whole line still fits the
// screen in the usual 17 px font. Without a fresh forecast the line stays
// as before: "Четвер, 17.12.2026". The full weather is on the weather
// screen.
//
// A build with -D USP_MINI_CLOCK_WEATHER=0 leaves this out (smaller
// firmware); its clock screen shows only the date, as before.
//
// Only plain data and text work here, so the host tests can check it
// (tests/test_clock_weather.cpp).
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef ARDUINO
#include <Arduino.h>
#else
#define PROGMEM
#ifndef memcpy_P
#define memcpy_P memcpy
#endif
#endif
#include "MiniRotation.h"       // shownDegrees()
#include "MiniWeatherCodes.h"   // Condition

#ifndef USP_MINI_CLOCK_WEATHER
#define USP_MINI_CLOCK_WEATHER 1
#endif

namespace uspmini {

// Short week day names, Sunday first (as in tm_wday): Ukrainian, Russian,
// English (two letters each, so the longest line fits the screen).
// Kept in flash memory, read with strncpy_P() on the panel.
static const char kShortWeekdays[3][7][8] PROGMEM = {
    {"Нд", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"},
    {"Вс", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"},
    {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"}};

// What the date line shows of the weather. The line is drawn again only
// when this changes, so other updates (air quality, the second place, the
// same weather again) do not touch it.
struct ClockWeather {
  bool shown = false;                    // false: the line stays as before
  int8_t degrees = 0;                    // whole °C, rounded as on the weather screen
  Condition icon = Condition::Unknown;   // which picture; Unknown: none
};
constexpr bool operator==(const ClockWeather& a, const ClockWeather& b) {
  return a.shown == b.shown && a.degrees == b.degrees && a.icon == b.icon;
}
constexpr bool operator!=(const ClockWeather& a, const ClockWeather& b) { return !(a == b); }

// Weather for the date line: `fresh` tells whether the main place has a
// fresh forecast, `degrees` is its temperature in °C, `code` its weather
// code. Nothing is shown without a fresh forecast or when the temperature
// is not a number in -90..70 (the range the forecast reader keeps).
inline ClockWeather clockWeather(bool fresh, float degrees, uint8_t code) {
  if (!fresh || !(degrees >= -90.0f && degrees <= 70.0f)) return {};
  return {true, int8_t(shownDegrees(degrees)), condition(code)};
}

// Temperature text. The sign is always shown, as on the weather screen:
// "+5°C", "-3°C", "+0°C".
template <size_t N>
void clockDegreesText(char (&out)[N], int degrees) {
  snprintf(out, N, "%+d\xC2\xB0" "C", degrees);   // "\xC2\xB0" is the degree sign
}

// The small weather pictures: 16 x 16 points, one bit per point, the left
// point is the highest bit. One picture for each Condition before Unknown.
constexpr int kClockIconSize = 16;
constexpr int kClockIconBefore = 6;   // space between the date and the picture
constexpr int kClockIconAfter = 3;    // space between the picture and the temperature
static const uint16_t kClockIcons[7][kClockIconSize] PROGMEM = {
    // Clear
   {0b0000000110000000,
    0b0000000110000000,
    0b0010000000000100,
    0b0001001111001000,
    0b0000011111100000,
    0b0000111111110000,
    0b0000111111110000,
    0b1100111111110011,
    0b1100111111110011,
    0b0000111111110000,
    0b0000111111110000,
    0b0000011111100000,
    0b0001001111001000,
    0b0010000000000100,
    0b0000000110000000,
    0b0000000110000000},
    // Cloud
   {0b0000000000000000,
    0b0000000000000000,
    0b0000000000000000,
    0b0000000000000000,
    0b0000000011110000,
    0b0000000111111000,
    0b0000011111111100,
    0b0001111111111100,
    0b0001111111111110,
    0b0011111111111110,
    0b0011111111111110,
    0b0001111111111100,
    0b0000000000000000,
    0b0000000000000000,
    0b0000000000000000,
    0b0000000000000000},
    // Fog
   {0b0000000000000000,
    0b0000000000000000,
    0b0000000011110000,
    0b0000000111111000,
    0b0000011111111100,
    0b0001111111111100,
    0b0001111111111110,
    0b0011111111111110,
    0b0011111111111110,
    0b0001111111111100,
    0b0000000000000000,
    0b0011111111111100,
    0b0000000000000000,
    0b0000111111111111,
    0b0000000000000000,
    0b0011111111110000},
    // Drizzle
   {0b0000000000000000,
    0b0000000000000000,
    0b0000000011110000,
    0b0000000111111000,
    0b0000011111111100,
    0b0001111111111100,
    0b0001111111111110,
    0b0011111111111110,
    0b0011111111111110,
    0b0001111111111100,
    0b0000000000000000,
    0b0000100010001000,
    0b0000000000000000,
    0b0001000100010000,
    0b0000000000000000,
    0b0000000000000000},
    // Rain
   {0b0000000000000000,
    0b0000000000000000,
    0b0000000011110000,
    0b0000000111111000,
    0b0000011111111100,
    0b0001111111111100,
    0b0001111111111110,
    0b0011111111111110,
    0b0011111111111110,
    0b0001111111111100,
    0b0000000000000000,
    0b0000010001000100,
    0b0000100010001000,
    0b0000100010001000,
    0b0000100010001000,
    0b0001000100010000},
    // Snow
   {0b0000000000000000,
    0b0000000110000000,
    0b0010000110000100,
    0b0001000110001000,
    0b0000100110010000,
    0b0000010110100000,
    0b0000001111000000,
    0b0111111111111110,
    0b0111111111111110,
    0b0000001111000000,
    0b0000010110100000,
    0b0000100110010000,
    0b0001000110001000,
    0b0010000110000100,
    0b0000000110000000,
    0b0000000000000000},
    // Storm
   {0b0000000000000000,
    0b0000000000000000,
    0b0000000011110000,
    0b0000000111111000,
    0b0000011111111100,
    0b0001111111111100,
    0b0001111111111110,
    0b0011111111111110,
    0b0011111111111110,
    0b0001111111111100,
    0b0000000001000000,
    0b0000000011000000,
    0b0000000110000000,
    0b0000001111000000,
    0b0000000010000000,
    0b0000000100000000}};

// One row of the picture `icon` (0..15 from the top), 0 for no picture or
// a row outside it. The row is copied out of flash memory with
// memcpy_P(): on ESP8266 a direct 16-bit read from flash stops the panel
// (exception 3), and Arduino_GFX.h turns pgm_read_word() into exactly
// such a read there.
inline uint16_t clockIconRow(Condition icon, int row) {
  if (icon >= Condition::Unknown || row < 0 || row >= kClockIconSize) return 0;
  uint16_t bits;
  memcpy_P(&bits, &kClockIcons[int(icon)][row], sizeof(bits));
  return bits;
}

// Width of the picture with the spaces around it; without a picture only
// a space between the date and the temperature.
constexpr int clockIconRoom(Condition icon) {
  return icon == Condition::Unknown ? kClockIconBefore
                                    : kClockIconBefore + kClockIconSize + kClockIconAfter;
}

}  // namespace uspmini
