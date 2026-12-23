#pragma once
#include <stdint.h>
#ifdef ARDUINO
#include <Arduino.h>
#endif

namespace uspmini {
// Each glyph starts on a byte boundary. Runs can cross rows.
class SmoothReader {
 public:
  explicit SmoothReader(const uint8_t* data) : data_(data) {}

  uint8_t next() {
    if (remaining_) {
      --remaining_;
      return value_;
    }
    value_ = nibble();
    if (value_ == 0 || value_ == 15) remaining_ = nibble();
    return value_;
  }

 private:
  uint8_t nibble() {
    if (low_) {
      low_ = false;
      return byte_ & 15;
    }
#ifdef ARDUINO
    byte_ = pgm_read_byte(data_);
#else
    byte_ = *data_;
#endif
    ++data_;
    low_ = true;
    return byte_ >> 4;
  }

  const uint8_t* data_;
  uint8_t remaining_ = 0, value_ = 0, byte_ = 0;
  bool low_ = false;
};
}  // namespace uspmini
