// Deterministic framing and mutation tests of the production provider reader.
#include "MiniHttpBody.h"
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace {
unsigned checks = 0;
uint32_t rng = 0x23bc71e5;
constexpr unsigned char kCanary = 0xa5;

uint32_t randomWord() {
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  return rng;
}

struct Reader {
  const std::string& wire;
  size_t pos = 0, calls = 0;
  int next() {
    // A malformed body must not spin at EOF.
    ++calls;
    assert(calls <= wire.size() + 1);
    return pos < wire.size() ? static_cast<unsigned char>(wire[pos++]) : -1;
  }
};

std::string payload(size_t n) {
  std::string out;
  while (out.size() < n) out += char(randomWord() & 255);
  return out;
}

std::string chunked(const std::string& body) {
  std::string wire;
  for (size_t pos = 0; pos < body.size();) {
    const size_t n = std::min(body.size() - pos, size_t(1 + randomWord() % 53));
    char length[16];
    std::snprintf(length, sizeof length, randomWord() & 1 ? "%zX" : "%zx", n);
    wire += length;
    wire += "\r\n";
    wire.append(body, pos, n);
    wire += "\r\n";
    pos += n;
  }
  return wire + "0\r\n\r\n";
}

// Guard both ends and the unwritten tail; on a refused response only the
// prefix may have been written. The firmware must ignore that prefix.
int read(const std::string& wire, int length, bool chunks, size_t cap,
         const std::string* expected = nullptr, size_t consumed = 0) {
  constexpr size_t guard = 16;
  std::vector<unsigned char> buf(cap + 2 * guard, kCanary);
  Reader reader{wire};
  int result = uspmini::readHttpBody(reader, length, chunks,
      reinterpret_cast<char*>(buf.data() + guard), cap);
  ++checks;
  assert(std::all_of(buf.begin(), buf.begin() + guard,
                     [](unsigned char b) { return b == kCanary; }));
  assert(std::all_of(buf.end() - guard, buf.end(),
                     [](unsigned char b) { return b == kCanary; }));
  if (result >= 0) {
    assert(size_t(result) <= cap);
    assert(std::all_of(buf.begin() + guard + result, buf.end(),
                       [](unsigned char b) { return b == kCanary; }));
  } else {
    assert(result == -1 || result == -2);
  }
  if (expected) {
    assert(result == int(expected->size()));
    assert(std::string(reinterpret_cast<char*>(buf.data() + guard), result) == *expected);
    assert(reader.pos == consumed);
  }
  return result;
}

void boundaries() {
  for (size_t cap : {0u, 1u, 15u, 16u, 255u, 256u, 2048u}) {
    assert(uspmini::httpBodyCapacity(-1, true, cap) == cap);
    for (int len : {-2, -1, 0, 1, 15, 16, 255, 256, 2048, 2049}) {
      const size_t expected = len > 0 && size_t(len) <= cap ? size_t(len) : 0;
      assert(uspmini::httpBodyCapacity(len, false, cap) == expected);
      assert(uspmini::httpBodyCapacity(len, true, cap) == (len < 0 ? cap : 0));
      const std::string body = payload(expected);
      if (expected) {
        read(body + "next", len, false, cap, &body, body.size());
        assert(read(body.substr(0, body.size() - 1), len, false, cap) < 0);
      } else assert(read("x", len, false, cap) < 0);
      if (len >= 0) assert(read("0\r\n\r\n", len, true, cap) < 0);
    }
  }
  const std::string empty;
  read("0\r\n\r\nnext", -1, true, 0, &empty, 5);
  for (const char* bad : {"", "1", "1\nA\r\n0\r\n\r\n", "1;ext=x\r\nA\r\n0\r\n\r\n",
                          "1\r\nA\n0\r\n\r\n", "0\r\nTrailer:x\r\n\r\n",
                          "000000000\r\n\r\n", "FFFFFFFF\r\n", "G\r\n",
                          "1\r\nA\r\n", "0\r\n\r", "2\r\nA"}) {
    assert(read(bad, -1, true, 2048) < 0);
  }
}

void generatedFrames() {
  for (unsigned i = 0; i < 500; ++i) {
    const size_t n = randomWord() % 2049;
    const std::string body = payload(n), wire = chunked(body);
    read(wire + "NEXT", -1, true, n, &body, wire.size());
    if (n) {
      assert(read(wire, -1, true, n - 1) < 0);
      read(body + "NEXT", int(n), false, n, &body, n);
    }
    if (i < 32) {
      for (size_t cut = 0; cut < wire.size(); ++cut)
        assert(read(wire.substr(0, cut), -1, true, n) < 0);
    }
  }
}

void mutations() {
  const std::string seed = chunked(payload(128));
  for (unsigned i = 0; i < 10000; ++i) {
    std::string wire = i % 2 ? seed : payload(randomWord() % 256);
    if (!wire.empty() && i % 2) {
      for (unsigned j = 0, n = 1 + randomWord() % 8; j < n && !wire.empty(); ++j) {
        const size_t at = randomWord() % wire.size();
        switch (randomWord() % 3) {
          case 0: wire[at] = char(randomWord() & 255); break;
          case 1: wire.erase(at, 1); break;
          default: wire.insert(at, 1, char(randomWord() & 255)); break;
        }
      }
    }
    const size_t cap = randomWord() % 257;
    read(wire, -1, true, cap);
    read(wire, int(randomWord() % 300) - 2, false, cap);
  }
}
}  // namespace

int main() {
  boundaries();
  generatedFrames();
  mutations();
  std::printf("PASS: %u framing, truncation and mutation cases\n", checks);
}
