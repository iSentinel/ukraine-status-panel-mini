// Tries the flip cards of the clock screen (src/MiniFlipClock.h) on a
// computer. Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_flip_clock.cpp -o /tmp/test_flip_clock
//   /tmp/test_flip_clock
//
// Checks in every layout that the cards stay between the city name and the
// line under the clock, that the digits of the real fonts fit on them, that
// the compact seconds touch nothing, and that the digits can be read on the
// cards of every theme. Then the order and the time of the pictures of a turn.
#include <cstdio>

#include "MiniClockLook.h"
#include "MiniFlipClock.h"
#include "MiniSmoothColor.h"
#include "MiniSmoothFit.h"
#include "MiniSmoothFont.h"
#include "MiniTheme.h"

using namespace uspmini;

namespace {

constexpr int kEdge = 4;   // the alert frame takes this many points

/** Prints one check and gives 1 when it failed. */
int check(const char* name, bool large, int format, bool ok) {
  std::printf("%-34s large=%d format=%d %s\n", name, large, format, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

/** Width of two digits; all ten digits have the same advance. */
int pairWidth(const SmoothFont& font) {
  SmoothGlyph g;
  return findSmooth(font, '0', g) ? 2 * g.advance : 0;
}

const SmoothFont& fontOf(FlipDigits digits) {
  return digits == FlipDigits::Huge ? kSmoothHuge
         : digits == FlipDigits::Clock ? kSmoothClock : kSmoothBig;
}

/** Places of the cards, of their digits and of the compact seconds. */
int checkLayout(bool large, uint8_t format) {
  const FlipLayout at = flipLayout(large, format);
  const TimeLayout& screen = large ? kTimeAlone : kTimeWithSecondClock;
  const SmoothFont& city = large ? kSmoothCity : kSmoothSmall;
  const SmoothFont& digits = fontOf(at.digits);
  const int cityBottom = screen.cityMid + (city.inkBottom - city.inkTop + 1) / 2;
  const int right = at.x + at.cards * at.width + (at.cards - 1) * at.gap;
  const int bottom = at.top + at.height;
  int failed = 0;
  failed += check("cards stay inside the edge", large, format, at.x >= kEdge && right <= 240 - kEdge);
  failed += check("cards are under the city", large, format, at.top >= cityBottom);
  failed += check("cards are above the line", large, format, bottom < screen.ruleY);
  failed += check("halves have the same height", large, format, (at.height - kFlipHinge) % 2 == 0);
  // The cells of the digits are rectangles: they must not reach the round
  // corners of the cards.
  failed += check("digits fit on a card", large, format,
                  pairWidth(digits) + 2 * kFlipRadius <= at.width &&
                      digits.inkBottom - digits.inkTop + 2 * kFlipRadius <= at.height);
  if (format != 2) return failed;
  const int top = at.secondsTop + kSmoothMid.inkTop;
  const int end = at.secondsX + pairWidth(kSmoothMid);
  failed += check("seconds are off the cards", large, format, top >= bottom || at.secondsX >= right);
  failed += check("seconds are above the line", large, format,
                  at.secondsTop + kSmoothMid.inkBottom < screen.ruleY);
  failed += check("seconds stay inside the edge", large, format, end <= 240 - kEdge);
  return failed;
}

/** The usual digits and seconds can be read on the cards of a theme. */
int checkTheme(uint8_t theme) {
  const uint16_t ink = themeColor(theme, ThemeColor::Ink);
  const uint16_t tile = smoothMix(ink, themeColor(theme, ThemeColor::Base), kFlipTileLevel);
  const bool ok = readable(ink, tile, true) &&
                  readable(themeColor(theme, ThemeColor::Muted), tile, true);
  std::printf("digits can be read, theme %d %s\n", theme, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

/** The turn: its pictures in order, each once, also over the overflow of
 *  millis(); a late update ends it. */
int checkMotion() {
  FlipMotion motion;
  int failed = motion.on();
  motion.start(0xFFFFFF00u, 865);
  for (uint32_t ms = 0; ms < kFlipMs; ms += 10) {
    const uint8_t want = ms % kFlipStepMs ? FlipMotion::kNone : uint8_t(ms / kFlipStepMs);
    failed += motion.due(0xFFFFFF00u + ms) != want || !motion.on();
  }
  failed += motion.from() != 865;
  failed += motion.due(0xFFFFFF00u + kFlipMs) != kFlipSteps || motion.on();
  motion.start(1000, 1);
  failed += motion.due(1000) != 0 || motion.due(9000) != kFlipSteps || motion.on();
  // The upper half gets lower, then the lower half gets higher.
  for (uint8_t step = 0; step < kFlipSteps; ++step) {
    const FlipStep now = flipStep(step);
    failed += now.lower != (step >= 3) || now.part < 1 || now.part > 5;
    if (step % 3) failed += (now.part > flipStep(step - 1).part) != now.lower;
  }
  std::printf("the turn of the cards %s\n", failed ? "FAIL" : "PASS");
  return failed;
}

}  // namespace

int main() {
  int failed = checkMotion();
  for (int large = 0; large < 2; ++large)
    for (uint8_t format = 0; format < 3; ++format) failed += checkLayout(large != 0, format);
  for (uint8_t theme = 0; theme < kThemeCount; ++theme) failed += checkTheme(theme);
  if (!validClockFace(0) || !validClockFace(1) || validClockFace(2) || validClockFace(-1)) ++failed;
  std::printf("%s\n", failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
