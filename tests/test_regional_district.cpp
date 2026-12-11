// Tries the district choice of the NEPTUN alert reader on a computer.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_regional_district.cpp -o /tmp/test_district
//   /tmp/test_district
//
// The sample has the shape of https://neptun.in.ua/api/v1/alerts: an alert
// in two raions of Kyiv oblast (14) and one for the whole Luhansk oblast (16).
// It also has fields the panel does not use ("reasons", "note"): they must
// be skipped, not break the reading.
#include <cstdio>
#include <cstring>
#include "MiniRegionalEvidence.h"

using uspmini::RegionalEvidence;
using uspmini::RegionalFrame;

// Gives the parser one character after another, -1 at the end.
struct TextReader {
  const char* text;
  size_t at = 0;
  int next() { return text[at] ? (unsigned char)text[at++] : -1; }
};

static const char kSample[] =
    "{\"version\":7,\"updatedAt\":\"2026-12-11T10:00:00Z\",\"raions\":["
    "{\"key\":\"бучанський\",\"name\":\"Бучанський район\",\"oblast\":\"Київська область\","
    "\"since\":\"2026-12-11T09:52:10Z\",\"level\":\"red\"},"
    "{\"key\":\"броварський\",\"name\":\"Броварський район\",\"oblast\":\"Київська область\","
    "\"since\":\"2026-12-11T09:52:10Z\",\"level\":\"yellow\",\"reasons\":[\"uav\",{\"a\":1}]}],"
    "\"note\":{\"x\":[1,2]},"
    "\"oblasts\":[{\"key\":\"луганська\",\"name\":\"Луганська область\","
    "\"oblast\":\"Луганська область\",\"since\":\"2026-12-11T06:00:00Z\",\"level\":\"red\"}]}";

static int g_failed = 0;

// Parse the sample for one region and district; compare the result.
static void expect(uint16_t region, const char* district, RegionalEvidence want,
                   uint16_t wantMatched) {
  TextReader reader{kSample};
  uspmini::RegionalParser<TextReader> parser(reader);
  parser.setDistrict(district);
  RegionalFrame frame;
  const bool ok = parser.parse(region, frame);
  const bool pass = ok && frame.evidence == want && frame.matched == wantMatched;
  if (!pass) g_failed++;
  std::printf("%s region %u district '%s': parsed %d, evidence %d, matched %u\n",
              pass ? "PASS" : "FAIL", region, district ? district : "",
              ok, int(frame.evidence), frame.matched);
}

int main() {
  expect(14, nullptr, RegionalEvidence::Active, 2);         // whole oblast
  expect(14, "бучанський", RegionalEvidence::Active, 1);    // red raion
  expect(14, "броварський", RegionalEvidence::Warning, 1);  // yellow raion
  expect(14, "обухівський", RegionalEvidence::Unknown, 0);  // quiet raion
  expect(16, "сватівський", RegionalEvidence::Active, 1);   // whole oblast alert
  expect(16, nullptr, RegionalEvidence::Active, 1);
  std::printf(g_failed ? "%d FAILED\n" : "all passed\n", g_failed);
  return g_failed ? 1 : 0;
}
