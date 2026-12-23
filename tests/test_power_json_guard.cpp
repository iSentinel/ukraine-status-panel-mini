// Test the production power JSON preflight without ArduinoJson or a network.
#include "MiniPowerJsonGuard.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
uspmini::PowerJsonGuard guard;
unsigned checks = 0;
uint32_t rng = 0xcba729d1;

uint32_t randomWord() {
  rng ^= rng << 13;
  rng ^= rng >> 17;
  rng ^= rng << 5;
  return rng;
}

// An exactly-sized allocation, with no terminating NUL, lets ASan detect
// any read past the declared body. Reuse the guard across failed and good
// replies, as the production caller can do.
void check(const std::string& text, bool accepted) {
  std::vector<char> bytes(text.begin(), text.end());
  const bool result = guard.check(bytes.data(), bytes.size());
  ++checks;
  if (result != accepted) {
    std::fprintf(stderr, "case %u: expected %d got %d (size %zu)\n",
                 checks, int(accepted), int(result), bytes.size());
    std::abort();
  }
}

std::string objectWithKeys(unsigned count) {
  std::string text = "{";
  for (unsigned i = 0; i < count; ++i) {
    if (i) text += ',';
    text += "\"k" + std::to_string(i) + "\":0";
  }
  return text + "}";
}

void boundaryTests() {
  assert(!guard.check(nullptr, 1));
  assert(!guard.check("", 0));
  check("", false);
  check("{}", true);
  check("[]", true);
  check(" \r\n\t{\"a\":1}\r\n", true);
  check(objectWithKeys(64), true);
  check(objectWithKeys(65), false);
  check("{\"outer\":" + objectWithKeys(63) + "}", true);
  check("{\"outer\":" + objectWithKeys(64) + "}", false);
  check("[" + objectWithKeys(64) + "," + objectWithKeys(64) + "]", true);
  check(std::string(6, '[') + "0" + std::string(6, ']'), true);
  check(std::string(7, '[') + "0" + std::string(7, ']'), false);
  const std::string max = "\"" + std::string(2046, 'x') + "\"";
  check(max, true);
  check(max + " ", false);
  check(max.substr(0, max.size() - 1), false);
  check("{\"x\":0}", true);
}

void grammarTests() {
  for (const char* valid : {
      "null", "true", "false", "-0", "0.25", "-1.23e-42", "1E+2",
      R"({"a":1,"nested":{"a":2},"array":[{"a":3},{"a":4}]})",
      R"({"s":"\"\\\/\b\f\n\r\t\u0041\uD83D\uDE00"})",
      R"({"s":"\u007f\u0080\uD7ff\uE000\uFFFF"})",
      "{\"s\":\"\xc2\x80\xe0\xa0\x80\xf0\x90\x80\x80\xf4\x8f\xbf\xbf\"}"})
    check(valid, true);
  for (const char* invalid : {
      "true false", "nullx", "01", "-01", "+1", ".1", "1.", "-",
      "1e", "1e+", "1e+-1", "NaN", "Infinity",
      R"({"a":1,"a":2})", R"({"outer":{"a":1,"a":2}})",
      R"({"\u0061":1})", "{\"\xc3\xa1\":1}", "{\"\x7f\":1}",
      R"({"a":1,})", R"({"a" 1})", R"({"a":})", "[1,]", "[,1]", "[1 2]",
      R"({"s":"\u0000"})", R"({"s":"\uD800"})", R"({"s":"\uDC00"})",
      R"({"s":"\uD800\u0041"})", R"({"s":"\uD800\uD800"})",
      R"({"s":"\u12xz"})", R"({"s":"\x01"})",
      "\"\x80\"", "\"\xc0\x80\"", "\"\xc2\"", "\"\xe0\x9f\xbf\"",
      "\"\xed\xa0\x80\"", "\"\xf0\x8f\xbf\xbf\"", "\"\xf4\x90\x80\x80\"",
      "\"\xf5\x80\x80\x80\"", "\"\xe2\x82\"", "\"\x01\"", "\"\n\""}) {
    check(invalid, false);
    check("{\"recovered\":true}", true);
  }
}

std::string scalar() {
  switch (randomWord() % 6) {
    case 0: return "null";
    case 1: return "true";
    case 2: return "false";
    case 3: return "-" + std::to_string(randomWord()) + ".125e+2";
    case 4: return R"("temperature \u00b0C \"\\ \uD83D\uDE00")";
    default: return std::to_string(randomWord());
  }
}

std::string generate(unsigned depth) {
  if (!depth || randomWord() % 3 == 0) return scalar();
  const bool object = randomWord() & 1;
  std::string text = object ? "{" : "[";
  const unsigned count = randomWord() % 4;
  for (unsigned i = 0; i < count; ++i) {
    if (i) text += ",";
    if (object) text += "\"key" + std::to_string(i) + "\":";
    text += generate(depth - 1);
  }
  return text + (object ? "}" : "]");
}

void generatedTests() {
  for (unsigned i = 0; i < 4000; ++i) {
    const std::string text = "{\"payload\":" + generate(4) + "}";
    assert(text.size() <= 2048);
    check(text, true);
    check(text + "x", false);
    std::string corrupt = text;
    corrupt.insert(randomWord() % (text.size() + 1), 1, '\0');
    check(corrupt, false);
    check(text, true);
    if (i < 128) {
      // The outer object cannot end at any strict prefix.
      for (size_t cut = 0; cut < text.size(); ++cut)
        check(text.substr(0, cut), false);
    }
  }
}
}  // namespace

int main() {
  boundaryTests();
  grammarTests();
  generatedTests();
  std::printf("PASS: %u power JSON grammar, limits and recovery cases\n", checks);
}
