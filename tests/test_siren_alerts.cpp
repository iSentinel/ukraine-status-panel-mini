// The reader of the alert list of siren.pp.ua (src/MiniSirenAlerts.h).
//
// tests/samples has the lists of siren.pp.ua and NEPTUN recorded 15 seconds
// apart on 25 December 2026. For every region and every district both must
// say the same. The other cases are small lists written here.
// Run from the repository folder:
//   g++ -std=c++17 -I src tests/test_siren_alerts.cpp -o /tmp/t && /tmp/t
#undef NDEBUG
#define USP_MINI_ALERT_MAP 1
#include <cassert>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include "MiniRegionalState.h"
#include "MiniSirenAlerts.h"

using namespace uspmini;

namespace {
constexpr char kDayAgo[] = "2026-12-24T09:52:38";
constexpr uint16_t kRegions[] = {3,  4,  5,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18,
                                 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 31, 9999};

// Gives the parser one character after another, -1 at the end.
struct TextReader {
  const std::string& text;
  size_t at = 0;
  int next() { return at < text.size() ? (unsigned char)text[at++] : -1; }
};

std::string load(const char* path) {
  std::ifstream file(path);
  std::stringstream text;
  text << file.rdbuf();
  assert(!text.str().empty());
  return text.str();
}

template <template <class> class Parser>
bool read(const std::string& text, const RegionalChoice& choice, RegionalFrame& frame) {
  TextReader in{text};
  Parser<TextReader> parser(in);
  parser.setChoice(choice);
  return parser.parse(choice.region, frame);
}

// The keys of tests/alert_districts.json: "14": ["бориспільський",...],
template <class Visit> void eachDistrict(Visit visit) {
  std::istringstream lines(load("tests/alert_districts.json"));
  for (std::string line; std::getline(lines, line);) {
    size_t at = line.find('"');
    if (at == std::string::npos) continue;
    const uint16_t region = uint16_t(std::stoi(line.substr(at + 1)));
    at = line.find('[');
    while ((at = line.find('"', at + 1)) != std::string::npos) {
      const size_t end = line.find('"', at + 1);
      visit(region, line.substr(at + 1, end - at - 1));
      at = end;
    }
  }
}

void testSameAsNeptun() {
  const std::string siren = load("tests/samples/siren_alerts.json");
  const std::string neptun = load("tests/samples/neptun_alerts.json");
  AlertMap sirenMap, neptunMap;
  unsigned active = 0;
  const auto compare = [&](uint16_t region, const char* key) {
    RegionalChoice choice(region, key);
    choice.dayAgo = kDayAgo;
    RegionalFrame a, b;
    choice.map = &sirenMap;
    assert(read<SirenParser>(siren, choice, a));
    choice.map = &neptunMap;
    assert(read<RegionalParser>(neptun, choice, b));
    if (a.evidence != b.evidence)
      std::printf("region %u %s: %d, NEPTUN %d\n", region, key, int(a.evidence), int(b.evidence));
    assert(a.evidence == b.evidence);
    active += a.evidence != RegionalEvidence::Unknown;
  };
  for (const uint16_t region : kRegions) compare(region, "");
  eachDistrict([&](uint16_t region, const std::string& key) {
    if (sirenDistrict(region, key.c_str())) compare(region, key.c_str());
  });
  assert(active > 20);
  assert(sirenMap == neptunMap);
}

// Every district of the settings page has its own number, but for Crimea
// and four districts of Luhansk region: those stay with NEPTUN.
void testDistrictNumbers() {
  unsigned known = 0, unknown = 0;
  eachDistrict([&](uint16_t region, const std::string& key) {
    const uint16_t id = sirenDistrict(region, key.c_str());
    if (id) {
      ++known;
      assert(sirenRegion(id) == region);
    } else {
      ++unknown;
      assert(region == 9999 || region == 16);
    }
  });
  assert(known == sizeof(kSirenDistricts) / sizeof(kSirenDistricts[0]) && unknown == 14);
  assert(sirenDistrict(14, "бучанський") == 75 && sirenCommunityDistrict(703) == 75);
  assert(sirenCommunityDistrict(351) == 47 && sirenCityDistrict(564) == 149);
  assert(!sirenRegion(0) && !sirenRegion(31) && !sirenRegion(154));
  assert(!sirenCommunityDistrict(153) && !sirenCommunityDistrict(1612));
}

std::string item(const char* id, const char* kind, const char* type = "AIR",
                 const char* since = "2026-12-25T09:00:00Z", const char* level = "Yellow") {
  return std::string("{\"regionId\":\"") + id + "\",\"regionName\":\"x\",\"activeAlerts\":[{" +
         "\"regionId\":\"" + id + "\",\"regionType\":\"" + kind + "\",\"type\":\"" + type +
         "\",\"lastUpdate\":\"" + since + "\",\"activeAlertLevels\":[{\"alertLevel\":\"" + level +
         "\",\"reason\":\"\"}]}]}";
}

RegionalEvidence level(const std::string& items, uint16_t region, const char* key = "") {
  RegionalChoice choice(region, key);
  choice.dayAgo = kDayAgo;
  RegionalFrame frame;
  // As in the real list, Crimea always has an alert.
  assert(read<SirenParser>("[" + item("9999", "State") + "," + items + "]", choice, frame));
  return frame.evidence;
}

void testPlaces() {
  const auto kNone = RegionalEvidence::Unknown;
  const auto kYellow = RegionalEvidence::Warning;
  const auto kRed = RegionalEvidence::Active;
  assert(level(item("75", "District"), 14) == kYellow);
  assert(level(item("75", "District"), 14, "бучанський") == kYellow);
  assert(level(item("75", "District"), 14, "броварський") == kNone);
  assert(level(item("14", "State"), 14, "броварський") == kYellow);   // the whole region
  assert(level(item("564", "State"), 12, "запорізький") == kYellow);  // the city
  assert(level(item("564", "State"), 12, "бердянський") == kNone);
  assert(level(item("703", "Community"), 14, "бучанський") == kYellow);
  assert(level(item("703", "Community", "AIR", "2026-12-24T09:00:00Z"), 14) == kNone);  // old
  assert(level(item("75", "District", "AIR", "2026-12-01T09:00:00Z"), 14) == kYellow);
  assert(level(item("75", "District") + "," + item("14", "State", "ARTILLERY"), 14) == kYellow);
  assert(level(item("75", "District") + "," + item("76", "District", "AIR",
               "2026-12-25T09:00:00Z", "Red"), 14) == kRed);
  assert(level(item("75", "District", "AIR", "2026-12-25T09:00:00Z", "Purple"), 14) == kRed);
}

// The list names the start of the oldest community that still counts: when
// its day is over, the panel reads the list again even if nothing changed.
void testOldestCommunity() {
  const auto oldest = [](const std::string& items) {
    RegionalChoice choice(14, "");
    choice.dayAgo = kDayAgo;
    RegionalFrame frame;
    assert(read<SirenParser>("[" + item("9999", "State") + items + "]", choice, frame));
    return std::string(frame.oldest);
  };
  assert(oldest("").empty());
  assert(oldest("," + item("75", "District", "AIR", "2026-12-24T10:00:00Z")).empty());
  assert(oldest("," + item("703", "Community", "AIR", "2026-12-24T09:00:00Z")).empty());   // old
  assert(oldest("," + item("703", "Community", "AIR", "2026-12-25T01:00:00Z") + "," +
                item("351", "Community", "AIR", "2026-12-24T10:00:00.5Z")) == "2026-12-24T10:00:00");
}

// Silence or a damaged list is never an all-clear: the list is refused.
void testRefused() {
  const std::string one = item("75", "District");
  const auto refused = [](const std::string& text, const char* key = "") {
    RegionalFrame frame;
    return !read<SirenParser>(text, RegionalChoice(14, key), frame);
  };
  assert(!refused("[" + one + "]"));
  for (size_t cut = 0; cut <= one.size(); ++cut) assert(refused("[" + one.substr(0, cut)));
  assert(refused("[]") && refused("{}") && refused("") && refused("[" + one + "]x"));
  assert(refused("[" + one + "," + item("999", "District") + "]"));    // unknown district
  assert(refused("[" + one + "," + item("75", "Village") + "]"));      // unknown kind of place
  assert(refused("[{\"regionId\":\"75\"}]"));                          // no list of alerts
  assert(refused("[" + item("703", "Community", "ARTILLERY") + "]"));   // no air alert at all
  assert(refused("[" + item("75x", "District") + "]"));
  assert(refused("[" + one + "]", "невідомий"));
}

// What the panel shows 70 s after an alert of community 703, when the list
// then has `record` and stays the same (code 304).
RegionalDisplay shownAfter(const std::string& record) {
  RegionalChoice choice(14, "бучанський");
  choice.dayAgo = kDayAgo;
  RegionalState state(14);
  const std::string lists[] = {item("703", "Community", "AIR", "2026-12-25T09:00:00Z", "Red"), record};
  uint32_t now = 0;
  for (const auto& list : lists) {
    RegionalFrame frame;
    if (read<SirenParser>("[" + item("9999", "State") + "," + list + "]", choice, frame)) {
      frame.version = now + 1;
      assert(state.observe(14, frame, now));
      if (now) while (now < 70000) state.repeat(now += 10000);
    }
    now = now ? now : 10000;
  }
  return state.state(70000);
}

// A damaged record of a community must not end the alert of its district:
// the list is refused, so the panel asks NEPTUN.
void testDamagedCommunity() {
  const auto one = [](const char* id, const char* since) {
    return item(id, "Community", "AIR", since, "Red");
  };
  const char* const kFresh = "2026-12-25T09:00:00Z";
  assert(shownAfter(one("703", kFresh)) == RegionalDisplay::ReportedActive);
  assert(shownAfter(one("703", "2026-00-25T09:00:00Z")) == RegionalDisplay::StaleActive);
  assert(shownAfter(one("1612", kFresh)) == RegionalDisplay::StaleActive);
  // An alert that is really older than a day still ends, whatever its place.
  assert(shownAfter(one("703", "2026-12-24T09:00:00Z")) == RegionalDisplay::Clear);
  assert(shownAfter(one("1612", "2026-12-24T09:00:00Z")) == RegionalDisplay::Clear);

  const auto good = [&](const std::string& record) {
    RegionalChoice choice(14, "");
    choice.dayAgo = kDayAgo;
    RegionalFrame frame;
    return read<SirenParser>("[" + item("9999", "State") + "," + record + "]", choice, frame);
  };
  for (const char* since : {"2026-12-25T09:00:00Z", "2026-12-25T09:00:00.123456Z", "2024-02-29T00:00:00Z"})
    assert(good(one("703", since)));
  for (const char* since : {"", "2026-12-25", "2026-12-25T09:00:00", "2026-13-25T09:00:00Z",
                            "2026-02-29T09:00:00Z", "2026-12-00T09:00:00Z", "2026-12-25T24:00:00Z",
                            "2026-12-25T09:60:00Z", "2026-12-25 09:00:00Z", "0000-00-00T00:00:00Z",
                            "2026-12-25T09:00:00.Z", "2026-12-25T09:00:00Zx",
                            "2026-12-25T09:00:00+02:00"})
    assert(!good(one("703", since)));
  assert(!good(one("153", kFresh)));                  // below the first community
  assert(!good(item("65550", "State")));              // not region 14 (65550 = 65536 + 14)
}

// The answer about one place: it may be empty, but must not name another place.
void testOnePlace() {
  const auto one = [](const std::string& items, const char* key, RegionalFrame& frame) {
    RegionalChoice choice(14, key);
    choice.dayAgo = kDayAgo;
    choice.onePlace = true;
    return read<SirenParser>("[" + items + "]", choice, frame);
  };
  const std::string own = item("75", "District");
  RegionalFrame frame;
  assert(one("", "", frame) && frame.evidence == RegionalEvidence::Unknown && !frame.entries);
  assert(one("", "бучанський", frame) && frame.evidence == RegionalEvidence::Unknown);
  assert(one(own, "", frame) && frame.evidence == RegionalEvidence::Warning);
  // For a district: also the alert of its region and those of its communities.
  assert(one(item("14", "State", "AIR", "2026-12-25T09:00:00Z", "Red"), "бучанський", frame));
  assert(frame.evidence == RegionalEvidence::Active);
  assert(one(item("703", "Community"), "бучанський", frame));
  assert(frame.evidence == RegionalEvidence::Warning);
  // An old community alone is a good answer without an alert.
  assert(one(item("703", "Community", "AIR", "2026-12-24T09:00:00Z"), "", frame));
  assert(frame.evidence == RegionalEvidence::Unknown);
  assert(!one(item("19", "State"), "", frame) && !one(own + "," + item("9999", "State"), "", frame));
  assert(!one(own, "броварський", frame));   // the alert of another district
  assert(!one(own + ",", "", frame) && !one("null", "", frame) && !one("]", "", frame));
  for (size_t cut = 1; cut < own.size(); ++cut) assert(!one(own.substr(0, cut), "", frame));
}

// Which places siren.pp.ua is asked about first, and with which address.
void testUse() {
  for (const uint16_t region : kRegions) {
    const bool city = region == 12 || region == 17 || region == 22;
    if (region != 31)
      assert(sirenUse(region, "") == (city ? SirenUse::StandIn : SirenUse::First));
  }
  assert(sirenUse(12, "запорізький") == SirenUse::StandIn);
  assert(sirenUse(12, "бердянський") == SirenUse::First);
  assert(sirenUse(14, "бучанський") == SirenUse::First);
  assert(sirenUse(16, "алчевський") == SirenUse::None);
  char url[64];
  sirenPlaceUrl(url, 9999, "");
  assert(!strcmp(url, "https://siren.pp.ua/uasiren/v1/regions/9999/alerts?scope=all"));
  sirenPlaceUrl(url, 14, "бучанський");
  assert(!strcmp(url, "https://siren.pp.ua/uasiren/v1/regions/75/alerts?scope=all"));
}

// "Not changed" counts like the same list read again.
void testRepeat() {
  RegionalState state(14);
  assert(!state.repeat(0));
  RegionalFrame frame;
  frame.version = 1;
  frame.evidence = RegionalEvidence::Active;
  frame.entries = frame.matched = 1;
  assert(state.observe(14, frame, 0));
  for (uint32_t now = 10000; now <= 120000; now += 10000) assert(state.repeat(now));
  assert(state.state(125000) == RegionalDisplay::ReportedActive);
  assert(state.observe(14, RegionalFrame{}, 130000));
  for (uint32_t now = 140000; now < 190000; now += 10000) {
    assert(state.repeat(now));
    assert(state.state(now) == RegionalDisplay::StaleActive);   // not clear before a minute
  }
  assert(state.repeat(190000) && state.state(190000) == RegionalDisplay::Clear);
}
}  // namespace

int main() {
  testDistrictNumbers();
  testSameAsNeptun();
  testPlaces();
  testOldestCommunity();
  testRefused();
  testOnePlace();
  testUse();
  testDamagedCommunity();
  testRepeat();
  std::puts("PASS: siren.pp.ua: same alerts as NEPTUN, damaged lists refused");
}
