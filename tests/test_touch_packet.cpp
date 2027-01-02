// Answers of the CST9220 touch chip: places, no finger, damaged answers.
#include "MiniTouchPacket.h"
#include <cassert>
#include <cstdio>

using namespace uspmini;

static TouchPoint read(int rawX, int rawY, uint8_t state = 0x06, uint8_t fingers = 1,
                       uint8_t ack = kTouchAck) {
  const uint8_t data[kTouchPacketBytes] = {
      state, uint8_t(rawX >> 4), uint8_t(rawY >> 4), uint8_t((rawX & 15) << 4 | (rawY & 15)),
      0, fingers, ack};
  return touchPoint(data, 480);
}

int main() {
  const TouchPoint p = read(100, 300);
  assert(p.down && p.x == 180 && p.y == 100);
  assert(read(0, 0).x == 479 && read(0, 0).y == 0);          // corners stay on the screen
  assert(read(480, 480).x == 0 && read(480, 480).y == 479);
  assert(read(100, 300, 0x06, 2).down);                      // two fingers: the first counts
  assert(!read(100, 300, 0x00).down);                        // the finger has left
  assert(!read(100, 300, 0x06, 0).down);
  assert(!read(100, 300, 0x06, 3).down);
  assert(!read(100, 300, 0x06, 1, 0x00).down);               // no end mark
  assert(!read(4095, 300).down && !read(100, 4095).down);    // outside the glass
  const TouchPoint once = turnedPoint(p, 1, 480), twice = turnedPoint(p, 2, 480);
  assert(once.down && once.x == 100 && once.y == 299);       // the picture is turned by a quarter
  assert(twice.x == 299 && twice.y == 379);
  assert(turnedPoint(p, 0, 480).x == p.x && turnedPoint(turnedPoint(p, 3, 480), 1, 480).y == p.y);
  std::puts("PASS: touch places, no finger and damaged answers");
}
