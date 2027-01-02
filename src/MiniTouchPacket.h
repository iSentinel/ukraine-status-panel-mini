#pragma once
// One answer of the CST9220 touch chip, turned into a place on the screen.
// The meaning of the bytes comes from SensorLib (TouchDrvCST92xx.cpp, MIT).
// Tests: tests/test_touch_packet.cpp.
#include <stdint.h>

namespace uspmini {
constexpr uint8_t kTouchPacketBytes = 7;   // the first finger and the end mark
constexpr uint8_t kTouchAck = 0xAB;

struct TouchPoint { bool down; int16_t x, y; };

/**
 * @param data `kTouchPacketBytes` bytes read from register 0xD000
 * @param size width and height of the screen in points
 * @return the first finger, already turned the way the glass is mounted
 */
inline TouchPoint touchPoint(const uint8_t* data, int16_t size) {
  const TouchPoint none{false, 0, 0};
  const uint8_t fingers = data[5] & 0x7F;
  if (data[6] != kTouchAck || fingers < 1 || fingers > 2) return none;
  if ((data[0] & 0x0F) != 0x06) return none;   // 6: the finger is on the glass
  const int16_t rawX = int16_t(data[1] << 4 | data[3] >> 4);
  const int16_t rawY = int16_t(data[2] << 4 | (data[3] & 0x0F));
  if (rawX > size || rawY > size) return none;
  // The glass is mounted turned by a quarter: the two directions change places.
  const int16_t last = int16_t(size - 1);
  const int16_t x = int16_t(size - rawY);
  return {true, x > last ? last : x, rawX > last ? last : rawX};
}

/** The same place on a picture turned by `rotation` quarters (0..3), as in
 *  GlassCo5300::setRotation(). */
inline TouchPoint turnedPoint(TouchPoint p, uint8_t rotation, int16_t size) {
  for (rotation &= 3; rotation; --rotation) p = {p.down, p.y, int16_t(size - 1 - p.x)};
  return p;
}
}  // namespace uspmini
