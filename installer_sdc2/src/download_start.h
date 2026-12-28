#pragma once
// The start of the download. The first erase costs the clock its factory
// files, so before it the file must show that it is a program for this chip.
//
// No chip calls in here: tests/test_sdc2_installer_download.cpp runs it on a
// computer.
#include <stddef.h>
#include <stdint.h>

constexpr int kHeadBytes = 24;    // the header of a program file (esp_image_header_t)
constexpr int kHeadReads = 5;     // a slow connection may give it in pieces
constexpr uint8_t kMagic = 0xE9;  // its first byte
constexpr uint8_t kChipC2 = 12;   // its number for the ESP32-C2 (bytes 12 and 13)

// Reads until the whole header is there; `read(out, size)` gives the number
// of bytes. Returns how many came, or 0 when the connection ended or was too
// slow.
template <typename Read>
int readHead(Read read, uint8_t *buffer, int size) {
  int got = 0;
  for (int i = 0; i < kHeadReads && got < kHeadBytes; ++i) {
    const int n = read(buffer + got, size - got);
    if (n <= 0) return 0;
    got += n;
  }
  return got < kHeadBytes ? 0 : got;
}

// True when a file with this header is a program for the ESP32-C2.
inline bool forThisChip(const uint8_t *head) {
  return head[0] == kMagic && head[12] == kChipC2 && head[13] == 0;
}
