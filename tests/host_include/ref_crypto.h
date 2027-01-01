#pragma once
// Host-only MD5 and SHA-256 for the login test (tests/test_digest_auth.cpp);
// never on target include paths. On the panel these come from the chip's
// own libraries (see WebPortal.cpp). Written for clear reading, not speed.
// The test checks both against published examples before it uses them.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace refcrypto {

inline uint32_t rotl(uint32_t x, int n) { return (x << n) | (x >> (32 - n)); }
inline uint32_t rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

/**
 * `message` with the padding both hashes need: a 0x80 byte, zeros up to 56
 * bytes of the last 64-byte block, then the length in bits as 8 bytes
 * (lowest byte first for MD5, highest first for SHA-256).
 */
inline std::string padded(const std::string& message, bool lowFirst) {
  std::string out = message;
  out.push_back(char(0x80));
  while (out.size() % 64 != 56) out.push_back(0);
  const uint64_t bits = uint64_t(message.size()) * 8;
  for (int i = 0; i < 8; ++i) out.push_back(char(bits >> (lowFirst ? 8 * i : 56 - 8 * i)));
  return out;
}

/** One MD5 step function and message index for round `i` (RFC 1321). */
inline uint32_t md5Mix(int i, uint32_t b, uint32_t c, uint32_t d, int& g) {
  if (i < 16) { g = i; return (b & c) | (~b & d); }
  if (i < 32) { g = (5 * i + 1) % 16; return (d & b) | (~d & c); }
  if (i < 48) { g = (3 * i + 5) % 16; return b ^ c ^ d; }
  g = (7 * i) % 16;
  return c ^ (b | ~d);
}

/** MD5 of `message`, as 16 bytes. */
inline void md5(const std::string& message, uint8_t out[16]) {
  static const int shift[4][4] = {{7, 12, 17, 22}, {5, 9, 14, 20}, {4, 11, 16, 23}, {6, 10, 15, 21}};
  uint32_t h[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
  const std::string data = padded(message, true);
  for (size_t at = 0; at < data.size(); at += 64) {
    uint32_t w[16], a = h[0], b = h[1], c = h[2], d = h[3];
    memcpy(w, data.data() + at, 64);   // little-endian host, as every CI computer is
    for (int i = 0; i < 64; ++i) {
      int g = 0;
      const uint32_t f = md5Mix(i, b, c, d, g);
      // The table of constants: whole part of 2^32 * |sin(i + 1)|.
      const uint32_t k = uint32_t(uint64_t(4294967296.0L * __builtin_fabsl(__builtin_sinl(i + 1.0L))));
      const uint32_t next = b + rotl(a + f + k + w[g], shift[i / 16][i % 4]);
      a = d; d = c; c = b; b = next;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
  }
  memcpy(out, h, 16);
}

/** Set by a test: every hash fails, as on an ESP32 without free memory. */
inline bool hashFails = false;

/** Streaming SHA-256 with the three calls DigestAuth.h asks for. */
class Sha256 {
 public:
  void begin() { text_.clear(); }
  void add(const void* data, size_t n) { text_.append(static_cast<const char*>(data), n); }
  bool finish(uint8_t out[32]) {
    if (hashFails) return false;
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                     0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    const std::string data = padded(text_, false);
    for (size_t at = 0; at < data.size(); at += 64) block(h, data.data() + at);
    for (int i = 0; i < 32; ++i) out[i] = uint8_t(h[i / 4] >> (24 - 8 * (i % 4)));
    return true;
  }

 private:
  // The first 32 bits of the fractional parts of the cube roots of the
  // first 64 primes (FIPS 180-4).
  static uint32_t constant(int i) {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    return k[i];
  }

  // Mix one 64-byte block into the state `h`.
  static void block(uint32_t h[8], const char* data) {
    uint32_t w[64], s[8];
    for (int i = 0; i < 16; ++i)
      w[i] = uint32_t(uint8_t(data[4 * i])) << 24 | uint32_t(uint8_t(data[4 * i + 1])) << 16 |
             uint32_t(uint8_t(data[4 * i + 2])) << 8 | uint32_t(uint8_t(data[4 * i + 3]));
    for (int i = 16; i < 64; ++i)
      w[i] = w[i - 16] + (rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3)) + w[i - 7] +
             (rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10));
    memcpy(s, h, sizeof s);
    for (int i = 0; i < 64; ++i) {
      const uint32_t t1 = s[7] + (rotr(s[4], 6) ^ rotr(s[4], 11) ^ rotr(s[4], 25)) +
                          ((s[4] & s[5]) ^ (~s[4] & s[6])) + constant(i) + w[i];
      const uint32_t t2 = (rotr(s[0], 2) ^ rotr(s[0], 13) ^ rotr(s[0], 22)) +
                          ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
      for (int j = 7; j > 0; --j) s[j] = s[j - 1];
      s[4] += t1;
      s[0] = t1 + t2;
    }
    for (int i = 0; i < 8; ++i) h[i] += s[i];
  }

  std::string text_;
};

}  // namespace refcrypto
