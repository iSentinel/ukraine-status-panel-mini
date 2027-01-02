// Numbers with a fraction as text (src/MiniDecimal.h). They must look the
// same as with "%f", which the ESP8266 builds no longer have.
// Build: g++ -std=c++17 -I src tests/test_decimal.cpp
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include "MiniDecimal.h"

using namespace uspmini;

static int failed = 0;

// Compare with the usual printf() of the computer.
static void same(double v, int digits) {
  char want[32], got[32];
  const int n = std::snprintf(want, sizeof(want), "%.*f", digits, v);
  const int m = formatDecimal(got, sizeof(got), v, digits);
  if (n == m && !std::strcmp(want, got)) return;
  if (++failed < 20) std::printf("FAILED %.20g with %d digits: %s, not %s\n", v, digits, got, want);
}

static void check(const char* what, bool ok) {
  if (ok) return;
  ++failed;
  std::printf("FAILED: %s\n", what);
}

// Every coordinate is a float: the numbers of the settings, and all steps
// of 1/1024 degree, many of which lie exactly between two results.
static void testCoordinates() {
  for (float v : {0.0f, -0.0f, 50.45f, 30.52f, -90.0f, 90.0f, -180.0f, 180.0f, 179.999999f,
                  0.000005f, -0.000004f, 1e-30f, 44.95f, 33.123456f})
    for (int digits : {3, 5}) same(v, digits);
  for (int i = -180 * 1024; i <= 180 * 1024; ++i)
    for (int digits : {3, 5}) same(i / 1024.0f, digits);
}

// The home server sends doubles with 0 to 2 digits, below one billion.
static void testWidgetValues() {
  for (double v : {0.285, 1.005, 1.115, 2.675, 0.005, 0.015, 0.125, 0.375, 9.995, 99.999,
                   0.5, 1.5, 2.5, -2.5, -0.001, 999999999.0, 999999998.999, 999999999.99})
    for (int digits = 0; digits <= 2; ++digits) same(v, digits);
  for (int i = -200000; i <= 200000; ++i)
    for (int digits = 0; digits <= 2; ++digits) same(i / 1000.0, digits);
}

static void testRandom() {
  std::mt19937_64 random(20261231);
  std::uniform_real_distribution<double> power(-9, 9), sign(-1, 1);
  for (int i = 0; i < 300000; ++i) {
    const double v = std::copysign(std::pow(10, power(random)), sign(random));
    for (int digits = 0; digits <= 2; ++digits) same(v, digits);
    if (std::fabs(v) < 180) same(float(v), 5);
  }
}

// Whole numbers: temperature, humidity, wind.
static void testWhole() {
  for (int i = -9000; i <= 9000; ++i) {
    const float v = i / 10.0f;
    char want[16];
    std::snprintf(want, sizeof(want), "%.0f", v);
    if (wholeNumber(v) != std::atoi(want)) {
      ++failed;
      std::printf("FAILED: whole %g\n", v);
    }
  }
}

static void testRoom() {
  char small[5];
  check("a short place cuts the text and tells its length",
        formatDecimal(small, sizeof(small), -12.345, 3) == 7 && !std::strcmp(small, "-12."));
  char place[kCoordinateSize];
  check("the longest coordinate fits",
        formatDecimal(place, sizeof(place), -180, kDecimalDigits) == int(sizeof(place)) - 1);
}

int main() {
  testCoordinates();
  testWidgetValues();
  testRandom();
  testWhole();
  testRoom();
  std::printf("%s\n", failed ? "FAILED" : "numbers as text: ok");
  return failed != 0;
}
