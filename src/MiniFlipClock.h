#pragma once
// The clock screen with flip cards (setting "miniClockFace"): the hours and
// the minutes stand on two cards that are split in the middle, as on a
// split-flap clock. When the minute changes, the upper half of the old card
// folds down and the lower half of the new one opens (FlipMotion). The
// seconds change at once.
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
  Hands = 2,  // a clock with hands, only on the round screens (MiniRound.h)
};
#if USP_ROUND_SCREEN
constexpr bool validClockFace(int value) { return value >= 0 && value <= 2; }
#else
constexpr bool validClockFace(int value) { return value >= 0 && value <= 1; }
#endif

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

// One picture of a card that turns. First its upper half, still with the old
// digits, gets lower and shows the new digits behind it. Then the lower half
// with the new digits opens over the old ones.
struct FlipStep {
  bool lower;    // the lower half opens (false: the upper half folds)
  uint8_t part;  // height of the moving half, in sixths of its full height
};
constexpr FlipStep kFlipStill = {false, 0};   // a card that stands still
constexpr uint8_t kFlipSteps = 6;       // pictures of one turn
constexpr uint32_t kFlipStepMs = 60;    // time of one picture
constexpr uint32_t kFlipMs = kFlipSteps * kFlipStepMs;
constexpr FlipStep flipStep(uint8_t step) {
  return step < 3 ? FlipStep{false, uint8_t(5 - 2 * step)} : FlipStep{true, uint8_t(2 * step - 5)};
}

// The turn of the cards at a new minute. Nothing waits for it: each update
// of the screen asks which picture is due, so a busy panel leaves pictures
// out and the turn still ends in time.
class FlipMotion {
 public:
  // The cards showed `minute` (of the day) and begin to turn at `now` (ms).
  void start(uint32_t now, uint16_t minute) {
    startedAt_ = now;
    from_ = minute;
    drawn_ = kNone;
    on_ = true;
  }
  void stop() { on_ = false; }
  bool on() const { return on_; }
  uint16_t from() const { return from_; }
  // The picture to draw now: 0..kFlipSteps-1, kFlipSteps when the turn is
  // over (the cards then stand still), or kNone when nothing changed.
  uint8_t due(uint32_t now) {
    const uint32_t passed = (now - startedAt_) / kFlipStepMs;
    const uint8_t step = passed < kFlipSteps ? uint8_t(passed) : kFlipSteps;
    if (step == drawn_) return kNone;
    drawn_ = step;
    if (step == kFlipSteps) on_ = false;
    return step;
  }
  static constexpr uint8_t kNone = 255;

 private:
  uint32_t startedAt_ = 0;
  uint16_t from_ = 0;
  uint8_t drawn_ = kNone;
  bool on_ = false;
};

}  // namespace uspmini
