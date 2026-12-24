// Tries the alert map on a computer: the levels of the regions read from
// the NEPTUN list (src/MiniAlertMap.h, src/MiniRegionalEvidence.h), from the
// bytes of the answer to the levels the screen gets (src/MiniRegionalFraming.h,
// src/MiniAlertMapStore.h), and the table of the shapes (src/MiniAlertMapShapes.h). The drawn screen is
// checked by tests/test_screens.py (cases "map-...").
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_alert_map.cpp -o /tmp/test_map
//   /tmp/test_map
#define USP_MINI_ALERT_MAP 1
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

#include "MiniAlertMapShapes.h"
#include "MiniAlertMapStore.h"
#include "MiniBlockReader.h"
#include "MiniRegionalEvidence.h"
#include "MiniRegionalFraming.h"
#include "MiniRegionalState.h"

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
// (testAnswers() shows that nothing of such a list reaches the screen).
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

// ---- From the bytes of an answer to the screen -----------------------------
// MiniClient.cpp needs the chip, so this does the same steps with the same
// parts: body framing with its limit, parser, own alert, levels for the map.
constexpr uint32_t kBodyLimit = 65535;   // kRegionalMax of MiniClient.cpp

struct Panel {
  RegionalState own;    // the panel's own alert
  AlertMapStore map;
  uint32_t now = 1000;
  explicit Panel(uint16_t region) : region(region) { own.select(region); }

  // Reads one answer. `length` is its Content-Length, -1 when it comes in
  // chunks. True when the map took the levels.
  bool take(const std::string& body, int length, const char* district = "") {
    now += 10000;
    TextReader raw{body};
    using Framed = FramedReader<TextReader>;
    Framed framed(raw, length, length < 0, kBodyLimit);
    RegionalParser<Framed> parser(framed);
    AlertMap seen;
    RegionalChoice choice(region, district);
    choice.map = &seen;
    parser.setChoice(choice);
    RegionalFrame frame;
    const bool good = parser.parse(region, frame) && framed.complete();
    return good && own.observe(region, frame, now) && map.accept(seen, frame.version, now);
  }
  bool take(const std::string& body) { return take(body, int(body.size())); }
  uint16_t region;
};

// The body in chunks of at most `size` bytes, as an HTTP server sends it.
static std::string chunks(const std::string& body, size_t size) {
  std::string out;
  char head[16];
  for (size_t at = 0; at < body.size(); at += size) {
    const std::string part = body.substr(at, size);
    std::snprintf(head, sizeof(head), "%zx\r\n", part.size());
    out += head + part + "\r\n";
  }
  return out + "0\r\n\r\n";
}
// The list with `version` in place of 7.
static std::string versioned(std::string text, const char* version) {
  return text.replace(text.find(":7,") + 1, 1, version);
}

static void testAnswers() {
  const std::string chunked = chunks(kMixed, 100);
  Panel panel(20);
  check("an answer with a length is taken", panel.take(kMixed));
  check("the same answer in chunks is taken", panel.take(chunked, -1));
  const uint32_t before = panel.map.revision(), age = panel.map.ageMs(panel.now);

  bool refused = true;
  for (size_t cut = 0; cut < kMixed.size(); ++cut)
    refused = refused && !panel.take(kMixed.substr(0, cut), int(kMixed.size()));
  for (size_t cut = 0; cut < chunked.size(); ++cut)
    refused = refused && !panel.take(chunked.substr(0, cut), -1);
  check("an answer that breaks off anywhere is refused", refused);

  // A good list, made too long by spaces that JSON allows.
  const std::string big = kMixed + std::string(kBodyLimit + 1 - kMixed.size(), ' ');
  check("an answer of the largest size is taken",
        Panel(20).take(big.substr(0, kBodyLimit)));
  check("a larger one is refused, with a length and in chunks",
        !panel.take(big) && !panel.take(chunks(big, 4096), -1));
  std::string many;   // small records, more than the parser takes
  for (int i = 0; i < 513; ++i)
    many += (i ? "," : "") + record("x", "Львівська область", "red");
  check("too many records are refused", !panel.take(chunks(list("", many), 4096), -1));
  bool malformed = true;
  for (const std::string& bad : {std::string("[]"), std::string("{}"), kMixed + "x",
                                 list("", record("x", "Невідома область", "red")),
                                 std::string("<html>503</html>")})
    malformed = malformed && !panel.take(bad);
  check("answers in another form are refused", malformed);
  check("a refused answer changes nothing on the map and does not make it younger",
        panel.map.revision() == before && panel.map.ageMs(panel.now) > age &&
            panel.map.levels() && levels(*panel.map.levels(), 22, 2, 0));
  check("without a good answer the map gets old", !panel.map.fresh(panel.now));
}

// A connection that hands over at most `portion` bytes at a time and counts
// how often it is asked: each call costs the panel about a tenth of a
// millisecond, so reading byte by byte is too slow for a long list.
struct Connection {
  const std::string& data;
  size_t portion, at = 0;
  unsigned calls = 0;
  bool expired() const { return false; }
  bool connected() const { return at < data.size(); }
  int available() {
    ++calls;
    return int(std::min(portion, data.size() - at));
  }
  int read(uint8_t* to, size_t size) {
    ++calls;
    size = std::min(size, std::min(portion, data.size() - at));
    std::memcpy(to, data.data() + at, size);
    at += size;
    return int(size);
  }
};

// The names of all regions as the list writes them.
static const char* const kRegions[] = {
    "Вінницька область", "Волинська область", "Дніпропетровська область", "Донецька область",
    "Житомирська область", "Закарпатська область", "Запорізька область",
    "Івано-Франківська область", "Київська область", "Кіровоградська область",
    "Луганська область", "Львівська область", "Миколаївська область", "Одеська область",
    "Полтавська область", "Рівненська область", "Сумська область", "Тернопільська область",
    "Харківська область", "Херсонська область", "Хмельницька область", "Черкаська область",
    "Чернівецька область", "Чернігівська область", "Автономна Республіка Крим", "м. Київ"};

// An alert in the whole country: every region and six districts in each.
static std::string fullList() {
  std::string regions, districts;
  for (const char* name : kRegions) {
    regions += (regions.empty() ? "" : ",") + record("вся_область_довга_назва", name, "red");
    for (int i = 0; i < 6; ++i)
      districts += (districts.empty() ? "" : ",") +
                   record("довга_назва_району_області_ський", name, i % 2 ? "red" : "yellow");
  }
  return list(districts, regions);
}

static void testFullList() {
  const std::string text = fullList(), body = chunks(text, 1000);
  check("the full list is longer than 40 KB", text.size() > 40000);
  for (size_t portion : {size_t(1), size_t(512), size_t(4096)}) {
    Connection connection{body, portion};
    using Blocks = BlockReader<Connection>;
    Blocks blocks(connection, []() {});
    FramedReader<Blocks> framed(blocks, -1, true, kBodyLimit);
    RegionalParser<FramedReader<Blocks>> parser(framed);
    AlertMap map;
    RegionalChoice choice;
    choice.map = &map;
    parser.setChoice(choice);
    RegionalFrame frame;
    const bool good = parser.parse(choice.region, frame) && framed.complete();
    check("the full list is read, with an alert in all 26 regions",
          good && map.alerts() == kMapAreas);
    if (portion > 1)
      check("the connection is asked in blocks, not for each byte",
            connection.calls < body.size() / 50);
  }
}

// Two lists with the same version that do not say the same.
static void testConflicts() {
  Panel panel(20);   // Sumy
  check("the first list is taken", panel.take(kMixed) && panel.map.fresh(panel.now));
  std::string other = kMixed;   // one more alert, far from the own region
  other.insert(other.size() - 2, "," + record("львівська", "Львівська область", "red"));
  const RegionalDisplay own = panel.own.state(panel.now);
  check("a change elsewhere without a new version is refused", !panel.take(other));
  check("then no level is shown at all", !panel.map.levels() && !panel.map.fresh(panel.now));
  check("the own alert does not notice", panel.own.state(panel.now) == own);
  check("it is still refused the second time", !panel.take(other));
  check("the first list again is taken", panel.take(kMixed));
  check("a new version may say something else",
        panel.take(versioned(other, "8")) && levels(*panel.map.levels(), 27, 2, 0));
  // The own region changes without a new version: the alert check refuses
  // the list, so the map does not get it either.
  const uint32_t revision = panel.map.revision();
  check("a conflict in the own region does not reach the map",
        !panel.take(versioned(list("", ""), "8")) && panel.map.revision() == revision);
}

static void testStore() {
  AlertMapStore store;
  AlertMap red;
  red.note(27, 2, false);
  check("an empty store has nothing to show", !store.levels() && !store.fresh(0));
  store.accept(AlertMap{}, 1, 5000);
  const uint32_t first = store.revision();
  store.accept(AlertMap{}, 2, 9000);
  check("the same levels are younger, but not drawn again",
        store.revision() == first && store.ageMs(9000) == 0);
  store.accept(red, 3, 9000);
  check("other levels are drawn again", store.revision() != first);
  check("the levels are fresh for three minutes",
        store.fresh(9000 + kMapFreshMs - 1) && !store.fresh(9000 + kMapFreshMs));
  for (uint32_t days = 1; days < 60; ++days) store.tick(9000 + days * 86400000u);
  check("very old levels stay old when millis() starts again",
        !store.fresh(9000 + 59 * 86400000u));
  store.clear();
  check("a cleared store takes the same version with other levels",
        !store.levels() && store.accept(AlertMap{}, 3, 100));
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
  testAnswers();
  testFullList();
  testConflicts();
  testStore();
  testRequestRules();
  testShapes();
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
