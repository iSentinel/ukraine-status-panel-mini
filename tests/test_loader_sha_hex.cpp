#include "loader/LoaderShaHex.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main() {
  uint8_t digest[32], decoded[32];
  char hex[65], expected[65];
  for (unsigned base = 0; base < 256; base += 32) {
    for (unsigned i = 0; i < 32; ++i) {
      digest[i] = uint8_t(base + i);
      std::snprintf(expected + 2 * i, 3, "%02x", unsigned(digest[i]));
    }
    loader::shaHex(digest, hex);
    assert(std::strcmp(hex, expected) == 0);
    assert(loader::decodeShaHex(hex, 64, decoded));
    assert(std::memcmp(digest, decoded, 32) == 0);
    for (char& c : hex) if (c >= 'a' && c <= 'f') c -= 'a' - 'A';
    assert(loader::decodeShaHex(hex, 64, decoded));
    assert(std::memcmp(digest, decoded, 32) == 0);
  }
  for (size_t n = 0; n < 64; ++n)
    assert(!loader::decodeShaHex(hex, n, decoded));
  assert(!loader::decodeShaHex(hex, 65, decoded));
  for (size_t i = 0; i < 64; ++i) {
    const char saved = hex[i];
    for (unsigned c = 0; c < 256; ++c) {
      const bool valid = (c >= '0' && c <= '9') ||
                         (c >= 'a' && c <= 'f') ||
                         (c >= 'A' && c <= 'F');
      hex[i] = char(c);
      assert(loader::decodeShaHex(hex, 64, decoded) == valid);
    }
    hex[i] = saved;
  }
  assert(loader::decodeShaHex(hex, 64, decoded));
  assert(std::memcmp(digest, decoded, 32) == 0);
  std::puts("loader SHA-256 hex: PASS");
}
