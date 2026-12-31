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
    assert(n > 0 && n <= 255);
    pos = end + 2;
    body += wire.substr(pos, n);
    pos += n;
    assert(wire.substr(pos, 2) == "\r\n");
    pos += 2;
  }
  return body;
}

template <size_t Piece> static void check(int count, bool framed) {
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
  // The portal releases unused slots before HTTP transmission.
  doc.shrinkToFit();
  assert(!doc.overflowed());
  unsigned writes = 0;
  for (unsigned fail = 0; fail <= writes; ++fail) {
    Wire wire;
    wire.failAt = fail;
    smalltv::ChunkedSink<Wire> sink(wire, framed);
    smalltv::PieceWriter<Piece> out(sink);
    const bool ok = smalltv::sendDocument(doc, out, sink);
    assert(ok == (fail == 0));
    assert(wire.abandoned == (fail ? 1u : 0u));
    if (fail) {
      assert(wire.writes == fail);
    } else {
      writes = wire.writes;
      assert(writes == (expected.size() + Piece - 1) / Piece);
      assert((framed ? decode(wire.data) : wire.data) == expected);
    }
  }
}

// Check the one- and two-digit length boundaries, including a final
// partial piece after a full one. No zero chunk belongs to the sink.
template <size_t Piece> static void boundaries(bool framed) {
  for (size_t n : {0, 1, 15, 16, 127, 128, 129, 143, 144, 254, 255, 256, 257, 270, 271, 510, 511}) {
    const std::string input(n, 'x');
    Wire wire;
    smalltv::ChunkedSink<Wire> sink(wire, framed);
    smalltv::PieceWriter<Piece> out(sink);
    out.write(reinterpret_cast<const uint8_t*>(input.data()), n);
    out.flush();
    assert(out.sent() && wire.writes == (n + Piece - 1) / Piece);
    assert((framed ? decode(wire.data) : wire.data) == input);
  }
}

struct Capture : smalltv::Sink {
  std::string data;
  bool write(const char* p, size_t n) override {
    data.append(p, n);
    return true;
  }
};

template <class T> static void check(T v) {
  JsonDocument doc;
  doc.set(v);
  std::string expected;
  serializeJson(doc, expected);
  Capture sink;
  smalltv::PieceWriter<3> out(sink);
  smalltv::jsonout::value(out, v);
  out.flush();
  assert(out.sent() && sink.data == expected);
}

static void scalars() {
  check(false);
  check(true);
  for (int n = -128; n <= 127; ++n) {
    check(int8_t(n));
    check(uint8_t(n + 128));
  }
  check(int16_t(INT16_MIN));
  check(int16_t(INT16_MAX));
  check(uint16_t(UINT16_MAX));
  check(int32_t(INT32_MIN));
  check(int32_t(INT32_MAX));
  check(uint32_t(UINT32_MAX));
  check(int32_t(-1));
  check(uint32_t(0));
  check(1.25f);
}

// The replies of one kind of board: `Piece` bytes go out at once.
template <size_t Piece> static void pieces() {
  for (bool framed : {false, true}) {
    boundaries<Piece>(framed);
    for (int n = 0; n <= 25; ++n) check<Piece>(n, framed);
  }
}

int main() {
  scalars();
  pieces<128>();   // ESP8266
  pieces<255>();   // ESP32 boards
  std::puts("test_scan_response: OK");
}
