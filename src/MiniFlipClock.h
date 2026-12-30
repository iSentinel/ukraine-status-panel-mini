#pragma once
// The clock screen with flip cards (setting "miniClockFace"): the hours and
// the minutes stand on two cards that are split in the middle, as on a
// split-flap clock. The cards do not move: the digits change at once.
//
// The cards take the rows of the large clock. The city name, the line, the
// date and the second clock keep their places (MiniTimeHeaderLayout.h).
//
// Only plain numbers here, so the host tests can check them. MiniMode.cpp
// draws the cards.
#include <stdint.h>
#include "MiniTimeHeaderLayout.h"

namespace uspmini {

// Looks of the large clock. The numbers are stored in the settings: never
// change them.
enum class ClockFace : uint8_t {
  Usual = 0,  // plain digits, as before the setting
  Flip = 1,   // digits on split cards
};
constexpr bool validClockFace(int value) { return value >= 0 && value <= 1; }

// Digits on the cards, from the largest to the smallest font.
enum class FlipDigits : uint8_t { Huge, Clock, Big };

// Places of the cards and of the compact seconds.
struct FlipLayout {
  uint8_t cards;          // 2: hours and minutes, 3: the seconds as well
  FlipDigits digits;
  uint8_t x, top;         // corner of the first card
  uint8_t width, height;  // of one card
  uint8_t gap;            // between two cards
  uint8_t secondsX;       // compact seconds: left end of their two digits,
  uint8_t secondsTop;     // and top of their text cells (24 px font)
};
constexpr int kFlipHinge = 2;   // rows between the two halves of a card
constexpr int kFlipRadius = 5;  // of the corners
constexpr unsigned kFlipTileLevel = 3;  // colour of the cards: 3/15 text colour, the rest background

// Layout for a time format (0 "HH:MM", 1 "HH:MM:SS", 2 "HH:MM" and compact
// seconds). `large`: the roomier clock screen, without a second clock. Its
// compact seconds stand under the cards, otherwise to the right of them.
constexpr FlipLayout flipLayout(bool large, uint8_t format) {
  if (format == 1) return {3, FlipDigits::Big, 9, uint8_t(large ? 80 : 43), 70, 54, 6, 0, 0};
  if (large) return {2, FlipDigits::Huge, 10, 66, 106, uint8_t(format == 2 ? 62 : 84), 8, 103, 126};
  if (format == 2) return {2, FlipDigits::Clock, 8, 42, 88, 54, 6, 198, 73};
  return {2, FlipDigits::Clock, 24, 42, 92, 54, 8, 0, 0};
}

}  // namespace uspmini
