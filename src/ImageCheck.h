// ImageCheck.h — is an uploaded file a whole, undamaged ESP8266 firmware?
//
// The loader (src/loader) feeds every received piece of the file to a
// Checker before it goes to flash, and asks finish() at the end, before the
// new firmware is marked for installation. A file that fails is never
// installed: the old firmware keeps running.
//
// What a good file looks like. The build tool of the ESP8266 core (elf2bin)
// writes one file made of two parts:
//   - offset 0:    the boot loader (eboot), starting with the byte 0xE9;
//   - offset 4096: the program, again starting with 0xE9;
//   - offset 4112: the size of the whole file and a CRC-32 of the whole
//     file, both 4 bytes, little-endian. The CRC is computed with these
//     8 bytes taken as zero. The boot loader checks the same CRC at start.
// Byte 0 = 0x1F means a gzip file (.bin.gz): refused, because the core does
// not check a packed file before it unpacks it over the old firmware.
// Bytes 4..7 are the start address of the program; for an ESP8266 it lies
// in 0x40100000..0x4010FFFF (ESP32 files also start with 0xE9, but not
// with this address).
//
// Pure: no Arduino types, so the same code can be tried on a computer
// (tests/test_image_check.cpp).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace imagecheck {

// Why a file was refused. The short codes go to the upload page, which
// shows them in the reader's language.
enum class Fault : uint8_t { None, Gzip, NotEsp8266, Size, Crc, Truncated };

inline const char* faultCode(Fault f) {
  switch (f) {
    case Fault::Gzip:       return "gzip";
    case Fault::NotEsp8266: return "not-esp8266";
    case Fault::Size:       return "size";
    case Fault::Crc:        return "crc";
    case Fault::Truncated:  return "truncated";
    default:                return "ok";
  }
}

constexpr uint32_t kAppOffset = 4096;              // where the program starts
constexpr uint32_t kFieldOffset = kAppOffset + 16;  // size and CRC fields
constexpr uint32_t kFieldEnd = kFieldOffset + 8;

// One byte of the CRC-32 that the ESP8266 core uses (crc32() in the core):
// highest bit first, polynomial 0x04C11DB7, start value 0xFFFFFFFF and no
// final inversion.
inline uint32_t crcByte(uint32_t crc, uint8_t byte) {
  crc ^= (uint32_t)byte << 24;
  for (int bit = 0; bit < 8; bit++)
    crc = (crc & 0x80000000u) ? (crc << 1) ^ 0x04C11DB7u : crc << 1;
  return crc;
}

class Checker {
 public:
  // Start a new file. `room` is the largest file the flash can take.
  void begin(uint32_t room) {
    room_ = room;
    got_ = size_ = want_ = entry_ = 0;
    crc_ = 0xFFFFFFFFu;
    fault_ = Fault::None;
  }

  // Check the next piece of the file. Once a fault is found, it stays.
  Fault feed(const uint8_t* data, size_t len) {
    for (size_t i = 0; i < len && fault_ == Fault::None; i++, got_++)
      fault_ = byte(data[i]);
    return fault_;
  }

  // The whole file has arrived: is it complete and is the CRC right?
  Fault finish() {
    if (fault_ != Fault::None) return fault_;
    if (got_ < kFieldEnd || got_ < size_) return fault_ = Fault::Truncated;
    return fault_ = (crc_ == want_) ? Fault::None : Fault::Crc;
  }

  uint32_t received() const { return got_; }

 private:
  // Check one byte at position got_ and add it to the CRC.
  Fault byte(uint8_t v) {
    if (got_ == 0 && v == 0x1F) return Fault::Gzip;
    if ((got_ == 0 || got_ == kAppOffset) && v != 0xE9) return Fault::NotEsp8266;
    if (got_ >= 4 && got_ < 8) entry_ |= (uint32_t)v << (8 * (got_ - 4));
    if (got_ == 7 && (entry_ & 0xFFFF0000u) != 0x40100000u) return Fault::NotEsp8266;
    if (got_ >= kFieldOffset && got_ < kFieldEnd) {
      field(got_ - kFieldOffset, v);
      v = 0;   // the CRC counts the size and CRC fields as zero
    }
    crc_ = crcByte(crc_, v);
    if (got_ + 1 == kFieldEnd && (size_ < kFieldEnd || size_ > room_)) return Fault::Size;
    if (got_ >= kFieldEnd && got_ >= size_) return Fault::Size;   // longer than it says
    return Fault::None;
  }

  // Collect the size (bytes 0..3) and the CRC (bytes 4..7) fields.
  void field(uint32_t index, uint8_t v) {
    if (index < 4) size_ |= (uint32_t)v << (8 * index);
    else want_ |= (uint32_t)v << (8 * (index - 4));
  }

  uint32_t room_ = 0;
  uint32_t got_ = 0;     // bytes received so far
  uint32_t size_ = 0;    // file size written in the file
  uint32_t want_ = 0;    // CRC written in the file
  uint32_t entry_ = 0;   // start address of the program
  uint32_t crc_ = 0xFFFFFFFFu;
  Fault fault_ = Fault::None;
};

}  // namespace imagecheck
