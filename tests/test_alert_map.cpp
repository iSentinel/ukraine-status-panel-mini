// Tries the alert map on a computer: the levels of the regions read from
// the NEPTUN list (src/MiniAlertMap.h, src/MiniRegionalEvidence.h) and the
// table of the shapes (src/MiniAlertMapShapes.h). The drawn screen is
// checked by tests/test_screens.py (cases "map-...").
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_alert_map.cpp -o /tmp/test_map
//   /tmp/test_map
#define USP_MINI_ALERT_MAP 1
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

#include "MiniAlertMapShapes.h"
#include "MiniRegionalEvidence.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++failed;
}

// Gives the parser one character after another, -1 at the end.
struct TextReader {
  const std::string& text;
  size_t at = 0;
  int next() { return at < text.size() ? (unsigned char)text[at++] : -1; }
};

// One record of the list: a district of `oblast` or the whole region.
static std::string record(const char* key, const char* oblast, const char* level) {
  return std::string("{\"key\":\"") + key + "\",\"name\":\"" + key + "\",\"oblast\":\"" +
         oblast + "\",\"since\":\"2026-12-23T10:00:00Z\",\"level\":\"" + level + "\"}";
}
static std::string list(const std::string& raions, const std::string& oblasts) {
  return "{\"version\":7,\"updatedAt\":\"2026-12-23T10:05:00Z\",\"raions\":[" + raions +
         "],\"oblasts\":[" + oblasts + "]}";
}

// Read `text` as the panel does for `choice`.
static bool parse(const std::string& text, const RegionalChoice& choice, RegionalFrame& frame) {
  TextReader reader{text};
  RegionalParser<TextReader> parser(reader);
  parser.setChoice(choice);
  return parser.parse(choice.region, frame);
}
// The map of `text`; `ok` gets whether the list was read to its end.
static AlertMap mapOf(const std::string& text, bool& ok) {
  AlertMap map;
  RegionalChoice choice;
  choice.map = &map;
  RegionalFrame frame;
  ok = parse(text, choice, frame);
  return map;
}

// Kharkiv: the whole region red. Sumy: one district red. Dnipro: the whole
// region yellow and a district red. Kyiv region: a yellow and a red
// district. Chernihiv: the whole region red and a district yellow. The city
// of Kyiv and Crimea: yellow and red.
static const std::string kMixed = list(
    record("сумський", "Сумська область", "red") + "," +
        record("нікопольський", "Дніпропетровська область", "red") + "," +
        record("бучанський", "Київська область", "yellow") + "," +
        record("броварський", "Київська область", "red") + "," +
        record("ніжинський", "Чернігівська область", "yellow"),
    record("харківська", "Харківська область", "red") + "," +
        record("дніпропетровська", "Дніпропетровська область", "yellow") + "," +
        record("чернігівська", "Чернігівська область", "red") + "," +
        record("київ", "м. Київ", "yellow") + "," +
        record("крим", "Автономна Республіка Крим", "red"));

static void testAreas() {
  std::set<unsigned> seen;
  bool same = true;
  for (unsigned region = 0; region < 65536; ++region) {
    const uint8_t area = mapArea(uint16_t(region));
    same = same && (area != 0) == validRegion(uint16_t(region)) && area <= kMapAreas;
    if (area) seen.insert(area);
  }
  check("every region has an area of its own, any other number has none",
        same && seen.size() == kMapAreas);
}

// True when the area of `region` has these levels.
static bool levels(const AlertMap& map, uint16_t region, int whole, int districts) {
  const uint8_t area = mapArea(region);
  return map.whole(area) == whole && map.districts(area) == districts;
}

static void testLevels() {
  bool ok = false;
  const AlertMap map = mapOf(kMixed, ok);
  check("a mixed list is read", ok);
  check("a red record of the whole region", levels(map, 22, 2, 0));
  check("only a district: the region itself has no level", levels(map, 20, 0, 2));
  check("a red district in a yellow region shows both", levels(map, 9, 1, 2));
  check("of two districts the higher level counts", levels(map, 14, 0, 2));
  check("a yellow district in a red region adds nothing", levels(map, 25, 2, 0));
  check("the city of Kyiv is not the Kyiv region", levels(map, 31, 1, 0));
  check("Crimea", levels(map, 9999, 2, 0));
  check("a region without a record has no level", levels(map, 27, 0, 0));
  check("seven areas have an alert", map.alerts() == 7);

  const AlertMap empty = mapOf(list("", ""), ok);
  check("an empty list is a map without alerts", ok && empty.alerts() == 0);
  check("equal lists give equal maps, others do not",
        mapOf(kMixed, ok) == map && !(empty == map));
}

// Every way to break the list off fails: the panel then keeps the old map
// (MiniClient calls noteAlertMap() only after a good answer).
static void testBrokenLists() {
  bool failedAll = true, ok = false;
  for (size_t length = 0; length < kMixed.size(); ++length) {
    mapOf(kMixed.substr(0, length), ok);
    failedAll = failedAll && !ok;
  }
  check("a list that breaks off anywhere is refused", failedAll);
  mapOf(list("", record("x", "Невідома область", "red")), ok);
  check("a list with an unknown region is refused", !ok);
  mapOf(list("", record("x", "Львівська область", "blue")), ok);
  check("a list with an unknown level is refused", !ok);
}

static bool sameFrame(const RegionalFrame& a, const RegionalFrame& b) {
  return a.evidence == b.evidence && a.version == b.version && a.entries == b.entries &&
         a.matched == b.matched && !std::strcmp(a.updatedAt, b.updatedAt);
}
// The panel's own alert must be the same with the map and without it.
static void testOwnAlertUntouched() {
  bool same = true;
  for (const std::string& text : {kMixed, list("", ""), kMixed.substr(0, kMixed.size() / 2)})
    for (unsigned region = 0; region < 10000; ++region) {
      if (!validRegion(uint16_t(region))) continue;
      for (const char* district : {"", "бучанський", "сумський"}) {
        RegionalChoice choice(uint16_t(region), district);
        RegionalFrame plain, mapped;
        const bool okPlain = parse(text, choice, plain);
        AlertMap map;
        choice.map = &map;
        const bool okMapped = parse(text, choice, mapped);
        same = same && okPlain == okMapped && sameFrame(plain, mapped);
      }
    }
  check("the own region's result is the same with and without the map", same);
}

static void testRequestRules() {
  check("outside Kyiv the alert check itself fills the map", !mapAsksItself(true, true));
  check("in Kyiv, or with alerts off, the map asks itself",
        mapAsksItself(false, true) && mapAsksItself(false, false) && mapAsksItself(true, false));
  check("a minute between requests, ten when the server asks to slow down",
        mapDelay(200) == 60000 && mapDelay(-1) == 60000 && mapDelay(500) == 60000 &&
            mapDelay(403) == 600000 && mapDelay(429) == 600000);
  check("the map gets old only after two missed requests", kMapFreshMs > 2 * mapDelay(200));
}

static void testShapes() {
  unsigned points[kMapAreas + 1] = {};
  size_t at = 0;
  bool good = true;
  for (int y = 0; y < kMapHeight; ++y) {
    int x = 0;
    while (good && x < kMapWidth) {
      good = at < sizeof(kMapRuns);
      if (!good) break;
      const uint8_t head = kMapRuns[at++];
      const uint8_t area = head >> 3;
      const int length = head & 7 ? head & 7 : at < sizeof(kMapRuns) ? kMapRuns[at++] : 0;
      good = area <= kMapAreas && length > 0;
      if (good) points[area] += unsigned(length);
      x += length;
    }
    good = good && x == kMapWidth;   // a run never goes on in the next row
  }
  check("the shapes table fills every row exactly and has nothing after it",
        good && at == sizeof(kMapRuns));
  bool all = true;
  for (int area = 1; area <= kMapAreas; ++area) all = all && points[area] >= 25;
  check("every area can be seen on the map, the city of Kyiv too", all);
}

int main() {
  testAreas();
  testLevels();
  testBrokenLists();
  testOwnAlertUntouched();
  testRequestRules();
  testShapes();
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
