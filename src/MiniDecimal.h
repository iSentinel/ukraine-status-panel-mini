// Numbers with a fraction as text, without "%f".
//
// The code behind "%f" takes 16 KB of the program on the ESP8266, so its
// builds are linked without it (tools/no_float_printf.py) and "%f" would
// print nothing there. Use these functions in every file that the ESP8266
// builds; tests/test_no_float_printf.py looks for a "%f".
//
// They round as "%f" does: to the nearest, and exactly halfway to the even
// digit (2.5 is "2", 3.5 is "4").
//
// This is exact for a float with up to five digits after the point, and for
// a double with up to two (tests/test_decimal.cpp). A tiny double with more
// digits, such as 0.0005 with three, may differ in the last digit.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "MiniFlashText.h"

namespace uspmini {

// The largest number of digits after the point.
constexpr int kDecimalDigits = 5;
// Room for a latitude or longitude with five digits: "-180.00000".
constexpr unsigned kCoordinateSize = 11;

/**
 * `v` times 10 to the power of `digits`, rounded to a whole number.
 *
 * @param v a number from 0 to below one billion.
 * @param digits 0 to kDecimalDigits.
 */
inline uint64_t scaledDecimal(double v, int digits) {
  // The fraction is kept as a whole number of 1/2^60 parts. Times ten, its
  // next digit stands above bit 60, so nothing is lost on the way.
  constexpr uint64_t kOne = uint64_t(1) << 60, kHalf = kOne / 2;
  const uint32_t whole = uint32_t(v);
  uint64_t scaled = whole, rest = uint64_t((v - whole) * double(kOne));
  for (; digits > 0; --digits) {
    rest *= 10;
    scaled = scaled * 10 + rest / kOne;
    rest %= kOne;
  }
  const bool up = rest > kHalf || (rest == kHalf && scaled % 2);
  return scaled + up;
}

/** The nearest whole number, as "%.0f" rounds. `v` is between -1e9 and 1e9. */
inline int wholeNumber(double v) {
  const int whole = int(scaledDecimal(fabs(v), 0));
  return v < 0 ? -whole : whole;
}

/**
 * Write `v` with `digits` digits after the point, as "%.*f" does.
 *
 * @param v a number between -1e9 and 1e9 (not included).
 * @param digits 0 to kDecimalDigits.
 * @return the length of the whole text, as snprintf() does.
 */
inline int formatDecimal(char* out, size_t size, double v, int digits) {
  const uint64_t scaled = scaledDecimal(fabs(v), digits);
  uint32_t unit = 1;
  for (int i = 0; i < digits; ++i) unit *= 10;
  const char* sign = signbit(v) ? "-" : "";
  const unsigned long whole = scaled / unit, part = scaled % unit;
  return digits ? USP_SNPRINTF(out, size, "%s%lu.%0*lu", sign, whole, digits, part)
                : USP_SNPRINTF(out, size, "%s%lu", sign, whole);
}

}  // namespace uspmini
