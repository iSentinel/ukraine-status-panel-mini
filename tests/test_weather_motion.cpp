// Tries the moving weather picture (src/MiniWeatherMotion.h) on a computer.
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_weather_motion.cpp -o /tmp/test_weather_motion
//   /tmp/test_weather_motion
//
// Checks that every kind of weather moves and unknown weather does not, that
// the movement has no jump when it starts again, that rain and snow fall
// down, that the left edge of the picture stays free and that lightning does not
// flash often. How it looks on the screen: tests/screen_cases.cpp.
#include <array>
#include <cstdio>
#include <set>

#include "MiniWeatherMotion.h"

using namespace uspmini;

namespace {

using Picture = std::array<std::array<uint16_t, kWeatherPicture>, kWeatherPicture>;

// One weather code of each kind; 1 has the sun behind the cloud.
constexpr uint8_t kCodes[] = {0, 1, 3, 45, 51, 61, 71, 95};
constexpr WeatherInks kInks = {0, 1, 2, 3, 4};
constexpr uint8_t kUnknownCode = 42;

/** Prints one check and gives 1 when it failed. */
int check(const char* name, int code, bool ok) {
  std::printf("%-44s code=%d %s\n", name, code, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

Picture draw(uint8_t code, uint8_t step) {
  Picture all;
  for (int row = 0; row < kWeatherPicture; ++row) {
    uint16_t points[kWeatherPicture];
    weatherMotionRow(points, row, code, step, kInks);
    for (int x = 0; x < kWeatherPicture; ++x) all[row][x] = points[x];
  }
  return all;
}

/** Every kind of weather has several pictures and a smooth start again. */
int checkMoves(uint8_t code) {
  std::set<Picture> seen;
  for (uint8_t step = 0; step < kWeatherSteps; ++step) seen.insert(draw(code, step));
  return check("moves", code, seen.size() >= 2) +
         check("starts again without a jump", code, draw(code, kWeatherSteps) == draw(code, 0));
}

/** Rows that hold the colour `ink` in column `x`, from row `top` down. */
std::set<int> rowsOf(const Picture& p, int x, int top, uint16_t ink) {
  std::set<int> rows;
  for (int row = top; row < kWeatherPicture; ++row)
    if (p[row][x] == ink) rows.insert(row);
  return rows;
}

/** A snowflake is one row lower at the next step. */
int checkSnowFalls() {
  // Column 20 is the middle of a flake that starts at row 30 at step 0.
  const std::set<int> now = rowsOf(draw(71, 0), 20, 28, kInks.cloud);
  const std::set<int> next = rowsOf(draw(71, 1), 20, 28, kInks.cloud);
  bool lower = !now.empty() && now.size() == next.size();
  for (int row : now) lower = lower && next.count(row + 1);
  return check("a snowflake falls", 71, lower);
}

/** Drops of rain are two rows lower at the next step, one to the left. */
int checkRainFalls() {
  bool lower = true;
  for (uint8_t step = 0; step < kWeatherSteps; ++step) {
    const Picture now = draw(61, step), next = draw(61, step + 1);
    for (int row = 28; row + 2 < kWeatherPicture; ++row)
      for (int x = 1; x < kWeatherPicture; ++x)
        lower = lower && (now[row][x] == kInks.rain) == (next[row + 2][x - 1] == kInks.rain);
  }
  return check("rain falls", 61, lower);
}

/** The left column stays free: nothing that drifts is cut off there. */
int checkInside(uint8_t code) {
  bool free = true;
  for (uint8_t step = 0; step < kWeatherSteps; ++step)
    for (const auto& row : draw(code, step)) free = free && !row.front();
  return check("the left edge is free", code, free);
}

/** At most three changes from dark to bright in any second. */
int checkLightning() {
  constexpr int kSecond = 1000 / kWeatherStepMs + 1;
  int most = 0;
  for (int from = 0; from < kWeatherSteps; ++from) {
    int flashes = 0;
    for (int i = from; i < from + kSecond; ++i) flashes += !weatherBolt(i) && weatherBolt(i + 1);
    if (flashes > most) most = flashes;
  }
  return check("lightning flashes seldom", 95, most >= 1 && most <= 3);
}

}  // namespace

int main() {
  int failed = checkSnowFalls() + checkRainFalls() + checkLightning();
  for (uint8_t code : kCodes) failed += checkMoves(code) + checkInside(code);
  failed += check("unknown weather does not move", kUnknownCode,
                  !weatherMoves(condition(kUnknownCode)) && weatherMoves(Condition::Clear));
  failed += check("the step follows the time", 0,
                  weatherStep(0) == 0 && weatherStep(kWeatherStepMs) == 1 &&
                      weatherStep(kWeatherStepMs * kWeatherSteps) == 0);
  std::printf("%s\n", failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
