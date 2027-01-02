#pragma once
// Care of an AMOLED screen: the whole picture moves a little every minute,
// so the same points do not shine all day.
//
// The steps are even numbers because the CO5300 screen chip takes only areas
// with an even start and an even size. Tests: tests/test_pixel_shift.cpp.
#include <stdint.h>

namespace uspmini {
struct PixelShift { int8_t x, y; };

constexpr int8_t kShiftReach = 4;         // the farthest move to each side, in points
constexpr uint8_t kShiftPlaces = 25;      // 5 x 5 places, two points apart

/**
 * Place of the picture in this minute. It goes through all 25 places row by
 * row, there and back in every second row, so one step moves it by two points.
 */
inline PixelShift pixelShift(uint32_t minute) {
  // There and back over the places, so the last one is not followed by a jump.
  const uint8_t turn = uint8_t(minute % (2 * (kShiftPlaces - 1)));
  const uint8_t place = turn < kShiftPlaces ? turn : uint8_t(2 * (kShiftPlaces - 1) - turn);
  const uint8_t row = place / 5, step = place % 5;
  const uint8_t column = row % 2 ? uint8_t(4 - step) : step;
  return {int8_t(column * 2 - kShiftReach), int8_t(row * 2 - kShiftReach)};
}

/** Middle of the night clock. It stands at 143 places far from each other,
 *  and each one comes once before the first one comes again. */
struct NightPlace { int x, y; };
constexpr int kNightColumns = 13, kNightRows = 11;
inline NightPlace nightPlace(uint32_t minute) {
  return {180 + 10 * int(minute * 5 % kNightColumns), 80 + 24 * int(minute * 3 % kNightRows)};
}
}  // namespace uspmini
