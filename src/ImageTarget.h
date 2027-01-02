#pragma once
#include <stddef.h>
#include <stdint.h>

// Wire format v1. The same role and layout are required across feature changes.
// Keep a single copy of this string in the executable, also exposed by status.
#if defined(USP_BOARD_PRO)
#define USP_LAYOUT_ID "dual220"
#elif defined(USP_BOARD_RADAR360) || defined(USP_BOARD_AMOLED216) || \
      defined(USP_BOARD_MUMA154) || defined(USP_BOARD_STRIP349)
#define USP_LAYOUT_ID "dual500"
#elif defined(ARDUINO_ARCH_ESP8266)
#define USP_LAYOUT_ID "4m1m"
#else
#define USP_LAYOUT_ID "dual180"
#endif

#if USP_MINI_POWER == 0
#define USP_FEATURE_ID "P"
#elif defined(USP_MINI_SHELLY) && USP_MINI_SHELLY == 0
#define USP_FEATURE_ID "N"
#else
#define USP_FEATURE_ID "S"
#endif

namespace targetid {
static constexpr char record[] = "@USP1:app:" FW_BOARD ":" USP_LAYOUT_ID ":" USP_FEATURE_ID "!";

// An accidental mismatch check, not a signature. File integrity is separate.
class Reader {
 public:
  void reset() { pos_ = hits_ = 0; bad_ = false; }

  void scan(uint8_t c) {
    if (bad_) return;
    if (pos_ == sizeof(record) - 3) {
      if (c != 'S' && c != 'N' && c != 'P') bad_ = true;
    } else if (c != static_cast<uint8_t>(record[pos_])) {
      // The first four bytes reserve the namespace, including future revisions.
      if (pos_ >= 4) bad_ = true;
      pos_ = c == '@' ? 1 : 0;
      return;
    }
    if (++pos_ == sizeof(record)) {
      pos_ = 0;
      if (++hits_ != 1) bad_ = true;
    }
  }

  bool matches() const { return !bad_ && hits_ == 1 && pos_ < 4; }
 private:
  uint8_t pos_ = 0, hits_ = 0;
  bool bad_ = false;
};

// Count the exact IDF image extent. Only the app's first mapped data
// segment can supply the target. The SDK validates the checksum and SHA.
class EspFrame {
 public:
  void reset() { *this = EspFrame{}; }

  bool feed(uint8_t c, uint8_t chip, Reader& reader) {
    const uint32_t at = offset_++;
    if (at < 24) {
      if (at == 1) left_ = c;
      return !(at == 0 && c != 0xe9) && !(at == 1 && (!c || c > 16)) &&
             !(at == 12 && c != chip) && !(at == 13 && c) && !(at == 23 && c != 1);
    }
    if (!left_) return at < end_;
    if (at < data_) {
      if (at >= data_ - 4) length_ |= uint32_t(c) << (8 * (at + 4 - data_));
      if (at == data_ - 1)
        return length_ && length_ <= 0x220000 && (data_ != 32 || length_ >= 256);
      return true;
    }
    if (data_ == 32) {
      if (at < 36 && c != uint8_t(0xabcd5432UL >> (8 * (at - 32)))) return false;
      if (at >= 288) reader.scan(c);
    }
    if (--length_ == 0) {
      data_ = at + 9;
      if (--left_ == 0) end_ = ((at + 1) | 15U) + 33;
    }
    return true;
  }

  bool complete() const { return end_ && offset_ == end_; }
 private:
  uint32_t offset_ = 0, data_ = 32, length_ = 0, end_ = 0;
  uint8_t left_ = 0;
};
}  // namespace targetid
