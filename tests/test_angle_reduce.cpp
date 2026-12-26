// Host test of src/AngleReduce.h: sine and cosine worked out from the
// reduced angle must be those of the angle itself, for every kind of float.
//
//   g++ -std=c++17 -I src -I tests/host_include tests/test_angle_reduce.cpp -o /tmp/t && /tmp/t
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "AngleReduce.h"

namespace {

int failed = 0;

float fromBits(uint32_t bits) {
  float x;
  std::memcpy(&x, &bits, sizeof(x));
  return x;
}

// Count a failed check and say which one it was.
void check(const char* what, bool ok) {
  if (ok) return;
  ++failed;
  std::printf("FAIL: %s\n", what);
}

// Compare with the double functions of this computer, which are exact
// enough for every float. A float itself holds about seven digits.
void checkAngle(float x) {
  float rest[2];
  const int turns = reduceAngle(x, rest);
  const double left = double(rest[0]) + rest[1];
  const double sines[4] = {std::sin(left), std::cos(left), -std::sin(left), -std::cos(left)};
  const double sine = std::sin(double(x)), cosine = std::cos(double(x));
  const bool small = std::fabs(left) <= 0.7853982;   // pi/4, rounded up
  if (small && std::fabs(sines[turns & 3] - sine) <= std::fabs(sine) * 1e-12 + 1e-16 &&
      std::fabs(sines[(turns + 1) & 3] - cosine) <= std::fabs(cosine) * 1e-12 + 1e-16) return;
  ++failed;
  std::printf("FAIL: angle %.9g gives %d turns and %.17g\n", x, turns, left);
}

// Small angles stay as they are, the sign of zero too.
void checkUnchanged(float x) {
  float rest[2] = {7, 7};
  const bool ok = reduceAngle(x, rest) == 0 && rest[1] == 0 &&
                  std::memcmp(&rest[0], &x, sizeof(x)) == 0;
  check("a small angle stays as it is", ok);
}

// No finite number goes in, not a number comes out.
void checkNoNumber(float x) {
  float rest[2] = {7, 7};
  reduceAngle(x, rest);
  check("no sine of infinity", std::isnan(rest[0]));
}

}  // namespace

int main() {
  // The angles of the panel: a few turns, for the sun and the map.
  for (int i = -40000; i <= 40000; ++i) checkAngle(i * 0.001f);
  // Just below, at and above every limit between two quarters.
  for (int quarter = -64; quarter <= 64; ++quarter) {
    const float limit = float((quarter + 0.5) * 1.57079632679489661923);
    checkAngle(std::nextafterf(limit, -1e9f));
    checkAngle(limit);
    checkAngle(std::nextafterf(limit, 1e9f));
  }
  // Every size up to the largest float, both signs.
  for (uint32_t bits = 0x3f490fd9; bits < 0x7f800000; bits += 997) {
    checkAngle(fromBits(bits));
    checkAngle(-fromBits(bits));
  }
  checkAngle(fromBits(0x7f7fffff));
  checkAngle(-fromBits(0x7f7fffff));
  for (float x : {0.0f, 1e-40f, 1e-10f, 0.5f, fromBits(0x3f490fd8)}) {
    checkUnchanged(x);
    checkUnchanged(-x);
  }
  for (float x : {INFINITY, NAN}) {
    checkNoNumber(x);
    checkNoNumber(-x);
  }
  if (failed) return 1;
  std::puts("angle reduction: all checks passed");
  return 0;
}
