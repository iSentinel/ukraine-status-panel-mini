#pragma once
#include <stddef.h>
#include <stdint.h>

namespace loader {
constexpr size_t kShaHex = 64;
inline bool decodeShaHex(const char* text, size_t len, uint8_t (&out)[32]) {
  if (len != kShaHex) return false;
  for (size_t i = 0; i < kShaHex; ++i) {
    const unsigned char c = text[i];
    const int n = c >= '0' && c <= '9' ? c - '0' :
                  c >= 'a' && c <= 'f' ? c - 'a' + 10 :
                  c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (n < 0) return false;
    if (i & 1) out[i / 2] |= uint8_t(n);
    else out[i / 2] = uint8_t(n << 4);
  }
  return true;
}

inline void shaHex(const uint8_t (&digest)[32], char (&out)[kShaHex + 1]) {
  for (size_t i = 0; i < sizeof(digest); ++i) {
    const uint8_t hi = digest[i] >> 4;
    const uint8_t lo = digest[i] & 15;
    out[2 * i] = hi < 10 ? '0' + hi : 'a' + hi - 10;
    out[2 * i + 1] = lo < 10 ? '0' + lo : 'a' + lo - 10;
  }
  out[kShaHex] = '\0';
}

}  // namespace loader
