// Direct scalar writer: exact comparison with ArduinoJson's old path.
#include <ArduinoJson.h>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include "JsonStream.h"

using namespace smalltv;
static int failed = 0;
static unsigned checks = 0;

class Capture : public Sink {
 public:
  bool write(const char* p, size_t n) override {
    text.append(p, n);
    return true;
  }
  std::string text;
};

template <class T> std::string direct(T v) {
  Capture sink;
  PieceWriter<3> out(sink);
  jsonout::value(out, v);
  out.flush();
  return sink.text;
}

template <class T> std::string original(T v) {
  JsonDocument doc;
  doc.set(v);
  std::string result;
  serializeJson(doc, result);
  return result;
}

template <class T> void check(T v) {
  ++checks;
  const std::string a = direct(v), b = original(v);
  if (a != b) {
    if (failed < 10) std::printf("FAILED: %s != %s\n", a.c_str(), b.c_str());
    ++failed;
  }
}

static void boundaries() {
  check(false); check(true);
  check(uint32_t(0)); check(uint32_t(4294967295u));
  check(int32_t(0)); check(std::numeric_limits<int32_t>::min());
  check(std::numeric_limits<int32_t>::max());
  check(int16_t(-32768)); check(uint16_t(65535));
  check(int8_t(-128)); check(uint8_t(255));
  check(long(-123)); check(static_cast<unsigned long>(123));
  check(int64_t(-9223372036854775807LL - 1));
  check(uint64_t(18446744073709551615ULL));
  check(1.25f); check(-1.5); check(std::numeric_limits<double>::infinity());
  check(static_cast<const char*>("a\n\"b")); check(nullptr);
}

static void randomIntegers() {
  uint32_t v = 0x9e3779b9u;
  for (unsigned i = 0; i < 10000; ++i) {
    v = v * 1664525u + 1013904223u;
    check(v);
    check(int32_t(v & 0x7fffffffu));
    check(-int32_t(v & 0x7fffffffu));
  }
}

class HashSink : public Sink {
 public:
  bool write(const char* p, size_t n) override {
    for (size_t i = 0; i < n; ++i) hash = (hash ^ uint8_t(p[i])) * 16777619u;
    return true;
  }
  uint32_t hash = 2166136261u;
};

static uint32_t bench(bool fast) {
  HashSink sink;
  PieceWriter<128> out(sink);
  const auto start = std::chrono::steady_clock::now();
  for (uint32_t i = 0; i < 200000; ++i) {
    const int32_t v = int32_t(i) - 100000;
    if (fast) jsonout::value(out, v);
    else {
      JsonDocument doc;
      doc.set(v);
      serializeJson(doc, out);
    }
    out.write(uint8_t(','));
  }
  out.flush();
  const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::steady_clock::now() - start).count();
  std::printf("%s: %lld us, hash %08x\n", fast ? "direct" : "original",
              static_cast<long long>(elapsed), unsigned(sink.hash));
  return sink.hash;
}

int main(int argc, char**) {
  boundaries();
  randomIntegers();
  if (argc > 1 && bench(false) != bench(true)) ++failed;
  std::printf("%u comparisons; %s\n", checks, failed ? "FAILED" : "PASS");
  return failed ? 1 : 0;
}
