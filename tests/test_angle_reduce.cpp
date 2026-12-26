// Host test of src/AngleReduce.h: sine and cosine worked out from the
// reduced angle must be those of the angle itself.
//
//   g++ -std=c++17 -I src tests/test_angle_reduce.cpp -o /tmp/t && /tmp/t
#include <cmath>
#include <cstdio>
#include "AngleReduce.h"

namespace {

int failed = 0;

// Compare with the double functions of this computer. `slack` is the
// largest difference allowed.
void checkAngle(float x, double slack) {
  float rest[2];
  const int turns = reduceAngle(x, rest);
  const double left = double(rest[0]) + rest[1];
  const double sines[4] = {std::sin(left), std::cos(left), -std::sin(left), -std::cos(left)};
  const double sine = sines[turns & 3], cosine = sines[(turns + 1) & 3];
  // Half a quarter turn, and a little more for the rounding of its limit.
  const bool small = std::fabs(left) <= 0.7853982 + 1e-6;
  if (small && std::fabs(sine - std::sin(double(x))) <= slack &&
      std::fabs(cosine - std::cos(double(x))) <= slack) return;
  ++failed;
  std::printf("FAIL: angle %.9g gives %d turns and %.9g\n", x, turns, left);
}

}  // namespace

int main() {
  // The angles of the panel: a few turns of the sun and the map.
  for (int i = -40000; i <= 40000; ++i) checkAngle(i * 0.001f, 1e-9);
  // Just below, at and above every limit between two quarters.
  for (int quarter = -64; quarter <= 64; ++quarter) {
    const float limit = float((quarter + 0.5) * 1.57079632679489661923);
    checkAngle(std::nextafterf(limit, -1e9f), 1e-9);
    checkAngle(limit, 1e-9);
    checkAngle(std::nextafterf(limit, 1e9f), 1e-9);
  }
  // Far more than the panel needs, up to the limit the header names.
  for (int i = -1000; i <= 1000; ++i) checkAngle(i * 1000.0f, 1e-8);
  if (failed) return 1;
  std::puts("angle reduction: all checks passed");
  return 0;
}
