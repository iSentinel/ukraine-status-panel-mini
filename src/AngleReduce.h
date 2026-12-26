// AngleReduce.h - a small replacement for one step of sinf() and cosf().
//
// Before it works out a sine, the C library moves the angle into the range
// from -45 to 45 degrees. For that step it carries tables for angles of any
// size. On the ESP8266 these tables take 976 bytes of RAM for good, and the
// check for an air alert needs this memory (issue 307). The panel uses only
// small angles: the position of the sun and distances on the map. For them
// the step is a short calculation, done here without a table.
#pragma once

/**
 * Move an angle into the range -pi/4 to pi/4 by whole quarter turns.
 *
 * Exact enough for float up to about one million radians either way.
 *
 * @param x     the angle in radians
 * @param rest  receives the angle left over, as the sum of two floats
 * @return the number of quarter turns taken away
 */
inline int reduceAngle(float x, float* rest) {
  constexpr double kQuarterTurn = 1.57079632679489661923;
  const double turns = double(x) / kQuarterTurn;
  const int whole = int(turns < 0 ? turns - 0.5 : turns + 0.5);
  const double left = double(x) - whole * kQuarterTurn;
  rest[0] = float(left);
  rest[1] = float(left - rest[0]);   // what the first float could not hold
  return whole;
}
