#pragma once
// The moving weather picture of the weather screens (setting
// "miniWeatherMotion", docs/WEATHER_MOTION.md): rain and snow fall, a cloud
// drifts, fog slides, lightning flashes and the rays of the sun change
// their length.
//
// The picture is worked out row by row from the number of the step, so it
// needs no picture in memory. Each row goes to the panel in one piece: the
// old picture is never wiped first, so nothing flickers.
//
// The cloud and the sun have the shapes of the still picture, weatherIcon()
// in MiniMode.cpp; checkWeatherMotion() in tests/screen_cases.cpp compares
// them. Only plain numbers here, so the host tests can check the movement
// (tests/test_weather_motion.cpp).
#include <stdint.h>
#include "MiniWeatherCodes.h"

namespace uspmini {

constexpr int kWeatherPicture = 40;        // width and height, in points
constexpr uint32_t kWeatherStepMs = 120;   // time of one step
constexpr uint8_t kWeatherSteps = 48;      // then the movement starts again

/** The step to show at the time `now` (millis()). */
constexpr uint8_t weatherStep(uint32_t now) { return now / kWeatherStepMs % kWeatherSteps; }

/** Weather that has a moving picture. */
constexpr bool weatherMoves(Condition c) { return c != Condition::Unknown; }

/** Colours of the picture. */
struct WeatherInks { uint16_t back, cloud, sun, rain, fog; };

/** A value that goes 0, 1 .. `top` and back to 0, a change every `every` steps. */
constexpr int weatherSwing(int step, int every, int top) {
  const int at = step / every % (2 * top);
  return at <= top ? at : 2 * top - at;
}

/** One row of the picture, filled from the back to the front. */
class WeatherRow {
 public:
  WeatherRow(uint16_t (&points)[kWeatherPicture], int row, uint16_t back)
      : points_(points), row_(row) {
    for (uint16_t& point : points_) point = back;
  }
  /** Points `left`..`right` of this row; what is outside the picture is cut off. */
  void span(int left, int right, uint16_t ink) {
    if (left < 0) left = 0;
    for (int x = left; x <= right && x < kWeatherPicture; ++x) points_[x] = ink;
  }
  /** The part of a filled circle that is in this row. */
  void disc(int x, int y, int radius, uint16_t ink) {
    const int dy = row_ - y;
    int half = radius;
    while (half >= 0 && half * half + dy * dy > radius * radius + radius) --half;
    if (half >= 0) span(x - half, x + half, ink);
  }

 private:
  uint16_t (&points_)[kWeatherPicture];
  int row_;
};

/** The cloud, moved to the right by `shift` points. */
inline void weatherCloud(WeatherRow& out, int row, int shift, uint16_t ink) {
  out.disc(12 + shift, 16, 8, ink);
  out.disc(23 + shift, 12, 10, ink);
  out.disc(31 + shift, 18, 7, ink);
  // The flat bottom: a bar with round ends.
  out.disc(10 + shift, 21, 5, ink);
  out.disc(32 + shift, 21, 5, ink);
  if (row >= 16 && row <= 26) out.span(10 + shift, 32 + shift, ink);
}

/** The sun: straight and slanting rays take turns in being long. */
inline void weatherSun(WeatherRow& out, int row, int step, uint16_t ink) {
  constexpr int kX = 20, kY = 19, kInner = 13, kShort = 14, kLong = 17;
  const bool straightLong = step / 4 % 2 == 0;
  const int straight = straightLong ? kLong : kShort;
  const int slanting = straightLong ? kShort : kLong;
  const int away = row < kY ? kY - row : row - kY;   // rows from the middle
  out.disc(kX, kY, 9, ink);
  if (away == 0) {
    out.span(kX - straight, kX - kInner, ink);
    out.span(kX + kInner, kX + straight, ink);
  }
  if (away >= kInner && away <= straight) out.span(kX, kX, ink);
  if (away >= kInner && away <= slanting) {
    out.span(kX - away, kX - away, ink);
    out.span(kX + away, kX + away, ink);
  }
}

/** Three lines of falling drops under the cloud; drizzle has short, slow and thin ones. */
inline void weatherDrops(WeatherRow& out, int row, int step, bool drizzle, uint16_t ink) {
  constexpr int kTop = 28, kEvery = 12;   // first row, rows from drop to drop
  if (row < kTop) return;
  const int fallen = drizzle ? step : 2 * step;
  for (int i = 0; i < 3; ++i) {
    // kWeatherSteps * 2 keeps the number positive.
    const int at = (row - fallen + 4 * i + kWeatherSteps * 2) % kEvery;
    const int x = 13 + 9 * i - (row - kTop) / 2;
    if (at < (drizzle ? 2 : 6)) out.span(x, drizzle ? x : x + 1, ink);
  }
}

/** Three snowflakes that fall out of the cloud and sway a little. */
inline void weatherFlakes(WeatherRow& out, int row, int step, uint16_t ink) {
  for (int i = 0; i < 3; ++i) {
    const int fallen = (step + 5 * i) % 16;
    const int away = row < 25 + fallen ? 25 + fallen - row : row - 25 - fallen;
    const int x = 11 + 9 * i + weatherSwing(fallen, 4, 1);
    if (away <= 2) out.span(x - 2 + away, x + 2 - away, ink);   // 5 points wide in the middle
  }
}

/** Two lines of fog that slide in opposite directions. */
inline void weatherFog(WeatherRow& out, int row, int step, uint16_t ink) {
  const int shift = weatherSwing(step, 3, 8) - 4;
  if (row == 31) out.span(7 + shift, 34 + shift, ink);
  if (row == 36) out.span(7 - shift, 34 - shift, ink);
}

/** Lightning: goes out twice in three seconds, otherwise it is there. */
constexpr bool weatherBolt(int step) { return step % 24 >= 8 || step % 24 == 4 || step % 24 == 5; }
inline void weatherLightning(WeatherRow& out, int row, uint16_t ink) {
  if (row >= 27 && row <= 34) out.span(49 - row, 22 + (row - 27) / 7, ink);
  if (row >= 32 && row <= 39) out.span(19 - (row - 32) / 7, 28 - (row - 32) * 10 / 7, ink);
}

/**
 * Work out one row of the moving picture.
 *
 * @param points the row, kWeatherPicture colours.
 * @param row    0 is the top row.
 * @param code   weather code (condition()); 1 has the sun behind the cloud.
 * @param step   weatherStep().
 */
inline void weatherMotionRow(uint16_t (&points)[kWeatherPicture], int row, uint8_t code,
                             uint8_t step, const WeatherInks& inks) {
  WeatherRow out(points, row, inks.back);
  const Condition c = condition(code);
  if (!weatherMoves(c)) return;
  if (c == Condition::Clear) { weatherSun(out, row, step, inks.sun); return; }
  if (c == Condition::Snow) weatherFlakes(out, row, step, inks.cloud);
  if (code == 1) out.disc(27, 11, 9, inks.sun);
  // A dry cloud drifts; above rain, snow, fog and lightning it stands still.
  const int shift = c == Condition::Cloud ? weatherSwing(step, 6, 4) - 3 : 0;
  weatherCloud(out, row, shift, inks.cloud);
  if (c == Condition::Fog) weatherFog(out, row, step, inks.fog);
  if (c == Condition::Rain || c == Condition::Drizzle)
    weatherDrops(out, row, step, c == Condition::Drizzle, inks.rain);
  if (c == Condition::Storm && weatherBolt(step)) weatherLightning(out, row, inks.sun);
}

}  // namespace uspmini
