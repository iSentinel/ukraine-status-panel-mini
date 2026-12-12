// Tries the strict JSON reading of the NEPTUN alert list
// (src/MiniRegionalEvidence.h) on a computer. Build and run from the
// repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_regional_json.cpp -o /tmp/test_regional_json
//   /tmp/test_regional_json
//
// A field the panel does not use may hold any valid JSON value and is
// skipped. Anything that is not valid JSON must make the whole list fail:
// wrong words (tru), wrong numbers (01, .5, 1.), brackets that do not
// match, missing commas or colons, bad escapes, broken UTF-8, a cut-off
// list, a list longer than the limit, and a field given twice.
#include <cstdio>
#include <string>
#include "MiniRegionalEvidence.h"

using uspmini::RegionalFrame;

// Gives the parser one character after another, -1 at the end.
struct TextReader {
  const std::string& text;
  size_t at = 0;
  int next() { return at < text.size() ? (unsigned char)text[at++] : -1; }
};

// A list with one red alert for Kyiv oblast (14) and `extra` added as one
// more field of the top object (for example "\"note\":1").
static std::string sample(const std::string& extra) {
  return "{\"version\":7,\"updatedAt\":\"2026-12-11T10:00:00Z\","
         "\"raions\":[],\"oblasts\":[{\"key\":\"київська\",\"name\":\"Київська область\","
         "\"oblast\":\"Київська область\",\"since\":\"2026-12-11T09:52:10Z\",\"level\":\"red\"}]" +
         (extra.empty() ? "" : "," + extra) + "}";
}

// True when the parser accepts the text.
static bool reads(const std::string& text, uint32_t maxBytes = 65536) {
  TextReader in{text};
  uspmini::RegionalParser<TextReader> parser(in, maxBytes);
  RegionalFrame frame;
  return parser.parse(14, frame) && frame.matched == 1;
}

static int g_failed = 0;

// Prints one check; `want` says whether the text must be accepted.
static void expect(const char* name, const std::string& text, bool want) {
  const bool got = reads(text);
  if (got != want) ++g_failed;
  std::printf("%-40s %s\n", name, got == want ? "PASS" : "FAIL");
}

int main() {
  expect("plain list", sample(""), true);
  expect("unknown field: nested value",
         sample("\"x\":{\"a\":[1,-2.5e3,true,null,{\"b\":\"\\u0436\\n\"}],\"c\":{}}"), true);
  expect("unknown field: empty list", sample("\"x\":[]"), true);
  expect("unknown field: zero and minus zero", sample("\"x\":[0,-0,0.0]"), true);
  expect("emoji as two escapes", sample("\"x\":\"\\ud83d\\ude80\""), true);
  expect("emoji as UTF-8 bytes", sample("\"x\":\"\xf0\x9f\x9a\x80\""), true);
  expect("long unknown key at the top",
         sample("\"" + std::string(40, 'k') + "\":{\"a\":1}"), true);
  expect("first half of an emoji alone", sample("\"x\":\"\\ud83d\""), false);
  expect("second half of an emoji alone", sample("\"x\":\"\\ude80\""), false);
  expect("word cut short (tru)", sample("\"x\":tru"), false);
  expect("word too long (truex)", sample("\"x\":truex"), false);
  expect("number with leading zero (01)", sample("\"x\":01"), false);
  expect("number without digits (.5)", sample("\"x\":.5"), false);
  expect("number ends with a dot (1.)", sample("\"x\":1."), false);
  expect("number with plus (+1)", sample("\"x\":+1"), false);
  expect("bare word (abc)", sample("\"x\":abc"), false);
  expect("brackets do not match", sample("\"x\":{\"a\":[1}]"), false);
  expect("missing comma in list", sample("\"x\":[1 2]"), false);
  expect("missing colon in object", sample("\"x\":{\"a\" 1}"), false);
  expect("comma before closing", sample("\"x\":[1,]"), false);
  expect("bad escape", sample("\"x\":\"a\\qb\""), false);
  expect("broken UTF-8", sample("\"x\":\"\xd0\x41\""), false);
  expect("too deep", sample("\"x\":" + std::string(20, '[') + std::string(20, ']')), false);
  expect("field given twice", sample("\"version\":8"), false);
  std::string cut = sample("");
  cut.pop_back();
  expect("cut off at the end", cut, false);
  const bool longFails = !reads(sample(""), 64);
  if (!longFails) ++g_failed;
  std::printf("%-40s %s\n", "longer than the limit", longFails ? "PASS" : "FAIL");
  std::printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
  return g_failed ? 1 : 0;
}
