#pragma once
// Own colours of the clock screen (owner's choice, review USP-072..075).
//
// Each part of the clock screen (a "role") may have its own colour, set in
// the web page as "#rrggbb". A part without a colour keeps the usual one.
// A colour that would be hard to read on the screen background is not
// used: the part keeps its usual colour (contrast check, USP-075).
// Alerts, warnings and the alert footer never use these colours.
//
// Only plain integer maths here, so the host tests can check it.
#include <stdint.h>

namespace uspmini {

// Parts of the clock screen that can have their own colour.
enum class ClockRole : uint8_t {
  Digits,       // hours and minutes of the large clock
  Colon,        // the ":" between hours, minutes and seconds
  Seconds,      // the seconds digits
  Date,         // week day and date
  City,         // main city name and the second clock's city name
  SecondClock,  // time of the second clock
};
constexpr int kClockRoleCount = 6;

// "No own colour": the part keeps its usual colour.
constexpr uint32_t kNoOwnColor = 0xFFFFFFFF;

// Where the compact seconds (time format 2) go.
enum class SecondsPosition : uint8_t {
  Usual,       // as before 0.5.3: right of HH:MM, or under a larger clock
  UpperRight,  // right of HH:MM, top of the seconds level with its top
  LowerRight,  // right of HH:MM, bottom level with its bottom
};
constexpr bool validSecondsPosition(int value) { return value >= 0 && value <= 2; }

// 0xRRGGBB to the screen's 5-6-5 bit colour.
constexpr uint16_t rgb565(uint32_t rgb) {
  return uint16_t(((rgb >> 8) & 0xF800) | ((rgb >> 5) & 0x07E0) | ((rgb >> 3) & 0x001F));
}

// How much light one colour channel gives, 0..10000, for a channel value
// 0..255. The screen's light is not proportional to the value (sRGB curve),
// so a table of 33 points is used with straight lines between them.
inline uint32_t channelLight(uint32_t value) {
  static const uint16_t kLight[33] = {
      0,    24,   52,   91,   143,  211,  293,  393,  509,  643,  796,
      968,  1160, 1373, 1607, 1862, 2140, 2441, 2765, 3113, 3485, 3882,
      4304, 4752, 5225, 5725, 6252, 6807, 7388, 7998, 8637, 9304, 10000};
  const uint32_t scaled = value * 32;   // position in the table times 255
  const uint32_t i = scaled / 255, part = scaled % 255;
  if (i >= 32) return kLight[32];
  return kLight[i] + (uint32_t(kLight[i + 1] - kLight[i]) * part) / 255;
}

// Brightness of a 5-6-5 bit colour as the eye sees it, 0..10000
// ("relative luminance" of the WCAG contrast rules).
inline uint32_t brightness565(uint16_t c) {
  // Stretch 5 and 6 bit channels to 0..255.
  const uint32_t r = ((c >> 11) & 31) * 255 / 31;
  const uint32_t g = ((c >> 5) & 63) * 255 / 63;
  const uint32_t b = (c & 31) * 255 / 31;
  return (2126 * channelLight(r) + 7152 * channelLight(g) + 722 * channelLight(b)) / 10000;
}

// Contrast between two colours times 100: 100 (same) .. 2100 (black and
// white). The WCAG rules ask for 450 for small text and 300 for large.
inline uint32_t contrastX100(uint16_t a, uint16_t b) {
  uint32_t light = brightness565(a) + 500, dark = brightness565(b) + 500;
  if (light < dark) { const uint32_t t = light; light = dark; dark = t; }
  return light * 100 / dark;
}

// Large text (the clock digits and seconds) may have a lower contrast.
constexpr uint32_t kSmallTextContrast = 450;
constexpr uint32_t kLargeTextContrast = 300;

// True when text of colour `fg` is easy to read on `bg`.
inline bool readable(uint16_t fg, uint16_t bg, bool large) {
  return contrastX100(fg, bg) >= (large ? kLargeTextContrast : kSmallTextContrast);
}

// True for the parts drawn in a large font (24 px and more).
constexpr bool largeRole(ClockRole role) {
  return role == ClockRole::Digits || role == ClockRole::Colon || role == ClockRole::Seconds;
}

// One number that changes when the look of the clock (uspmini::ClockFace of
// MiniFlipClock.h), the seconds place or any colour changes,
// so the screen knows it has to be drawn again (FNV-1a style mixing).
inline uint32_t clockLookKey(uint8_t face, uint8_t position, const uint32_t (&colors)[kClockRoleCount]) {
  uint32_t key = (2166136261u ^ position ^ uint32_t(face) << 8) * 16777619u;
  for (uint32_t color : colors) key = (key ^ color) * 16777619u;
  return key;
}

}  // namespace uspmini
