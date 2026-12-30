// Host test of how a small HTTPS answer (Kyiv alerts, weather, air quality,
// the firmware list) gets from the connection into its buffer (#482).
// tests/test_body_buffer.py cuts the code out of src/MiniClient.cpp into
// buffer_code.inc; DeadlineClient below stands in for the TLS connection.
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <string>

#include "MiniBlockReader.h"
#include "MiniHttpBody.h"

#define PSTR(text) text
namespace {
uint32_t clockMs = 0;
void delay(uint32_t ms) { clockMs += ms; }

struct DeadlineClient {
  std::string data;            // the answer; the connection ends after it
  size_t portion = 4096;       // most bytes that are ready at once
  bool silent = false;         // stays open after the last byte
  size_t closeAt = SIZE_MAX;   // here available() says 0 once, then the rest
                               // and the end of the connection come together
  size_t at = 0;
  unsigned reads = 0;
  bool closed = false;

  bool expired() const { return clockMs >= 6000; }
  bool connected() const { return !closed && (silent || at < data.size()); }
  int available() {
    if (at >= closeAt && !closed) {
      closed = true;
      return 0;
    }
    return int(std::min(portion, data.size() - at));
  }
  int read(uint8_t* to, size_t size) {
    ++reads;
    size = std::min(size, std::min(portion, data.size() - at));
    std::memcpy(to, data.data() + at, size);
    at += size;
    return int(size);
  }
};
}  // namespace

namespace uspmini {
namespace {
constexpr size_t kBodyMax = 2048;
#include "buffer_code.inc"

std::string chunks(const std::string& body, size_t size) {
  std::string out;
  char head[16];
  for (size_t at = 0; at < body.size(); at += size) {
    const std::string part = body.substr(at, size);
    std::snprintf(head, sizeof head, "%zx\r\n", part.size());
    out += head + part + "\r\n";
  }
  return out + "0\r\n\r\n";
}

struct Result {
  int bytes;
  std::string text;
};
Result receive(DeadlineClient& client, int length) {
  clockMs = 0;
  std::unique_ptr<char[]> body;
  BufferSink sink(body);
  const int bytes = sink.consume(client, length, length < 0);
  assert(sink.seen() == uint32_t(bytes > 0 ? bytes : 0));
  return {bytes, bytes > 0 ? std::string(body.get()) : ""};
}

std::string sample(size_t size) {
  std::string out;
  for (size_t i = 0; i < size; ++i) out += char('a' + i % 26);
  return out;
}

// The text is right for every size and every way the bytes come.
void testEveryPortion() {
  for (size_t size : {1u, 64u, 127u, 128u, 129u, 512u, 2048u}) {
    const std::string text = sample(size);
    for (size_t portion : {1u, 7u, 128u, 4096u}) {
      DeadlineClient whole{text, portion};
      assert(receive(whole, int(size)).text == text);
      for (size_t chunk : {5u, 300u, 4096u}) {
        DeadlineClient pieces{chunks(text, chunk), portion};
        assert(receive(pieces, -1).text == text);
      }
    }
  }
}

// The connection is asked for blocks, not for each of the bytes.
void testFewReads() {
  DeadlineClient whole{sample(2048)};
  receive(whole, 2048);
  assert(whole.reads == 16);
  DeadlineClient pieces{chunks(sample(2048), 2048)};
  receive(pieces, -1);
  assert(pieces.reads <= 17);
}

// The last bytes come together with the end of the connection (#445).
void testEndWithLastBytes() {
  const std::string text = sample(300);
  for (size_t at = 0; at < text.size(); at += 16) {
    DeadlineClient client{text, 16};
    client.closeAt = at;
    assert(receive(client, 300).text == text);
  }
}

// An answer that ends too early, stops coming or is too long is refused.
void testFaults() {
  const std::string text = sample(300), wire = chunks(text, 100);
  for (bool silent : {false, true}) {
    for (size_t cut = 0; cut < text.size(); ++cut) {
      DeadlineClient whole{text.substr(0, cut), 4096, silent};
      assert(receive(whole, 300).bytes < 0 && clockMs <= 6000);
    }
    for (size_t cut = 0; cut < wire.size(); ++cut) {
      DeadlineClient pieces{wire.substr(0, cut), 4096, silent};
      assert(receive(pieces, -1).bytes < 0 && clockMs <= 6000);
    }
  }
  DeadlineClient longer{sample(2049)};
  assert(receive(longer, 2049).bytes < 0 && longer.reads == 0);
  DeadlineClient chunked{chunks(sample(2049), 100)};
  assert(receive(chunked, -1).bytes < 0);
}
}  // namespace
}  // namespace uspmini

int main() {
  uspmini::testEveryPortion();
  uspmini::testFewReads();
  uspmini::testEndWithLastBytes();
  uspmini::testFaults();
  std::puts("PASS: small answers are read in blocks into their buffer");
}
