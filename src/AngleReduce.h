// AngleReduce.h - one step of sinf() and cosf(), with a small table in flash.
//
// Before it works out a sine, the C library takes whole quarter turns away
// from the angle. For that step it keeps tables that take 976 bytes of RAM
// for good on the ESP8266, and the check for an air alert needs this memory
// (issue 307). Here the same step reads 28 bytes from flash. It works for
// every angle a float can hold, like the one of the library.
#pragma once
#include <pgmspace.h>
#include <stdint.h>
#include <string.h>

// Quarter turns per radian (2 / pi) as a binary fraction. The first four
// bytes are in front of the point.
static const uint8_t kTurnsPerRadian[] PROGMEM = {
    0,    0,    0,    0,    0xA2, 0xF9, 0x83, 0x6E, 0x4E, 0x44,
    0x15, 0x29, 0xFC, 0x27, 0x57, 0xD1, 0xF5, 0x34, 0xDD, 0xC0,
    0xDB, 0x62, 0x95, 0x99, 0x3C, 0x43, 0x90, 0x41};

/** Four bytes of kTurnsPerRadian from place `at`, as one number. */
inline uint32_t turnsWord(uint8_t at) {
  uint32_t word = 0;
  for (uint8_t i = 0; i < 4; ++i) word = word << 8 | pgm_read_byte(kTurnsPerRadian + at + i);
  return word;
}

/**
 * Take whole quarter turns away from an angle.
 *
 * @param x     the angle in radians
 * @param rest  receives what is left, -pi/4 to pi/4, as the sum of two
 *              floats; not a number for an infinite angle
 * @return the number of quarter turns, right in its last two bits; these
 *         are all a sine needs
 */
inline int reduceAngle(float x, float* rest) {
  constexpr double kRadiansPerUnit = 1.57079632679489661923 / 4611686018427387904.0;  // pi/2 / 2^62
  uint32_t bits;
  memcpy(&bits, &x, sizeof(bits));
  const uint32_t size = bits & 0x7fffffff;   // without the sign
  if (size <= 0x3f490fd8 || size >= 0x7f800000) {   // up to pi/4, or no finite number
    rest[0] = size < 0x7f800000 ? x : x - x;
    rest[1] = 0;
    return 0;
  }
  // The angle is `digits` * 2^(exponent - 150). Of its product with 2/pi
  // only the part below four quarter turns counts, so the multiplication
  // starts at the byte of the table where that part begins.
  const uint32_t place = (size >> 23) - 120;
  const uint32_t digits = ((size & 0x7fffff) | 0x800000) << (place % 8);
  const uint8_t at = place / 8;
  // Two bits of whole quarter turns and 62 bits of the fraction.
  const uint64_t turns = (uint64_t(digits * turnsWord(at)) << 32) +
                         uint64_t(digits) * turnsWord(at + 4) +
                         (uint64_t(digits) * turnsWord(at + 8) >> 32);
  const int whole = int((turns + (uint64_t(1) << 61)) >> 62);   // the nearest one
  double left = double(int64_t(turns - (uint64_t(whole) << 62))) * kRadiansPerUnit;
  const bool negative = bits >> 31;
  if (negative) left = -left;
  rest[0] = float(left);
  rest[1] = float(left - rest[0]);   // what the first float could not hold
  return negative ? -whole : whole;
}
