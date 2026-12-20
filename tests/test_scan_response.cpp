// Compare the scan body with ArduinoJson's ordinary string output.
#include <cassert>
#include <cstdio>
#include <string>
#include "JsonStream.h"

struct Wire {
  std::string data;
  unsigned writes = 0;
  unsigned failAt = 0;
  unsigned abandoned = 0;

  size_t write(const uint8_t* p, size_t n) {
    if (++writes == failAt) return n - 1;
    data.append(reinterpret_cast<const char*>(p), n);
    return n;
  }
  void abandon() { ++abandoned; }
};

// The server, outside the sink, adds the final zero chunk.
static std::string decode(const std::string& wire) {
  std::string body;
  for (size_t pos = 0; pos < wire.size();) {
    const size_t end = wire.find("\r\n", pos);
    assert(end != std::string::npos);
    const size_t n = std::stoul(wire.substr(pos, end - pos), nullptr, 16);
    assert(n > 0 && n <= 128);
    pos = end + 2;
    body += wire.substr(pos, n);
    pos += n;
    assert(wire.substr(pos, 2) == "\r\n");
    pos += 2;
  }
  return body;
}

static void check(int count, bool framed) {
  JsonDocument doc;
  auto a = doc.to<JsonArray>();
  for (int i = 0; i < count; ++i) {
    auto o = a.add<JsonObject>();
    o["ssid"] = "A\"B\\C\nКиїв";
    o["rssi"] = -30 - i;
    o["enc"] = bool(i % 2);
  }
  assert(!doc.overflowed());
  std::string expected;
  serializeJson(doc, expected);
  unsigned writes = 0;
  for (unsigned fail = 0; fail <= writes; ++fail) {
    Wire wire;
    wire.failAt = fail;
    smalltv::ChunkedSink<Wire> sink(wire, framed);
    smalltv::PieceWriter<128> out(sink);
    const bool ok = smalltv::sendDocument(doc, out, sink);
    assert(ok == (fail == 0));
    assert(wire.abandoned == (fail ? 1u : 0u));
    if (fail) {
      assert(wire.writes == fail);
    } else {
      writes = wire.writes;
      assert(writes > 0);
      assert((framed ? decode(wire.data) : wire.data) == expected);
    }
  }
}

int main() {
  for (int n : {0, 1, 12, 25}) {
    check(n, false);
    check(n, true);
  }
  std::puts("test_scan_response: OK");
}
