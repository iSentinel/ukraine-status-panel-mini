// The reader of the alert list of siren.pp.ua (src/MiniSirenAlerts.h).
//
// tests/samples has the lists of siren.pp.ua and NEPTUN recorded 15 seconds
// apart on 25 December 2026. The list of siren.pp.ua is about the whole
// country: shortAnswer() takes one place out of it, as the service does. For
// every region and every district both must say the same. The other cases are small lists written here.
// Run from the repository folder:
//   g++ -std=c++17 -I src tests/test_siren_alerts.cpp -o /tmp/t && /tmp/t
#undef NDEBUG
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

// The records of a list of the whole country: {...},{...}
template <class Visit> void eachRecord(const std::string& list, Visit visit) {
  int depth = 0;
  size_t start = 0;
  for (size_t at = 0; at < list.size(); ++at) {
    if (list[at] == '{' && ++depth == 1) start = at;
    if (list[at] == '}' && --depth == 0) visit(list.substr(start, at + 1 - start));
  }
}

// What the service answers about one place: the records of the region, of its
// districts, communities and city. For a district only its own and the region.
std::string shortAnswer(const std::string& list, uint16_t region, uint16_t district) {
  std::string answer;
  eachRecord(list, [&](const std::string& record) {
    const size_t at = record.find("\"regionId\":\"");
    const uint32_t id = uint32_t(std::stoul(record.substr(at + 12)));
    const bool state = record.find("\"regionType\":\"State\"") != std::string::npos;
    const bool community = record.find("\"regionType\":\"Community\"") != std::string::npos;
    const uint16_t own = state ? sirenCityDistrict(id) : community ? sirenCommunityDistrict(id) : uint16_t(id);
    if ((own ? sirenRegion(own) : id) != region || (district && own && own != district)) return;
    answer += (answer.empty() ? "" : ",") + record;
  });
  return "[" + answer + "]";
}

void testSameAsNeptun() {
  const std::string siren = load("tests/samples/siren_alerts.json");
  const std::string neptun = load("tests/samples/neptun_alerts.json");
  unsigned active = 0;
  const auto compare = [&](uint16_t region, const char* key) {
    RegionalChoice choice(region, key);
    choice.dayAgo = kDayAgo;
    RegionalFrame a, b;
    const uint16_t district = key[0] ? sirenDistrict(region, key) : 0;
    assert(read<SirenParser>(shortAnswer(siren, region, district), choice, a));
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
  assert(read<SirenParser>("[" + items + "]", choice, frame));
  return frame.evidence;
}

void testPlaces() {
  const auto kNone = RegionalEvidence::Unknown;
  const auto kYellow = RegionalEvidence::Warning;
  const auto kRed = RegionalEvidence::Active;
  assert(level(item("75", "District"), 14) == kYellow);
  assert(level(item("75", "District"), 14, "бучанський") == kYellow);
  assert(level("", 14) == kNone && level("", 14, "бучанський") == kNone);   // no alert
  assert(level(item("14", "State"), 14, "броварський") == kYellow);   // the whole region
  assert(level(item("564", "State"), 12, "запорізький") == kYellow);  // the city
  assert(level(item("564", "State"), 12) == kYellow && level(item("1293", "State"), 22) == kYellow);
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
    assert(read<SirenParser>("[" + items + "]", choice, frame));
    return std::string(frame.oldest);
  };
  assert(oldest("").empty());
  assert(oldest(item("75", "District", "AIR", "2026-12-24T10:00:00Z")).empty());
  assert(oldest(item("703", "Community", "AIR", "2026-12-24T09:00:00Z")).empty());   // old
  assert(oldest(item("703", "Community", "AIR", "2026-12-25T01:00:00Z") + "," +
                item("704", "Community", "AIR", "2026-12-24T10:00:00.5Z")) == "2026-12-24T10:00:00");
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
  assert(!refused("[]") && refused("null") && refused("]") && refused("{}") && refused("") && refused("[" + one + "]x"));
  assert(refused("[" + one + "," + item("999", "District") + "]"));    // unknown district
  assert(refused("[" + one + "," + item("75", "Village") + "]"));      // unknown kind of place
  assert(refused("[{\"regionId\":\"75\"}]"));                          // no list of alerts
  assert(refused("[" + item("19", "State") + "]"));                    // another region
  assert(refused("[" + one + "," + item("9999", "State") + "]"));
  assert(refused("[" + one + "]", "броварський"));                     // another district
  assert(refused("[" + item("564", "State") + "]"));                   // a city of another region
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
    if (read<SirenParser>("[" + list + "]", choice, frame)) {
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

  // Records that do not count, but name a place outside the question: another
  // region, a community of another region or district.
  assert(shownAfter(item("19", "State", "ARTILLERY")) == RegionalDisplay::StaleActive);
  assert(shownAfter(one("154", "2026-12-01T09:00:00Z")) == RegionalDisplay::StaleActive);
  assert(shownAfter(item("76", "District", "ARTILLERY")) == RegionalDisplay::StaleActive);
  // The same when only the place around the alerts is another one.
  const auto around = [](const char* id, const std::string& alerts) {
    return std::string("{\"regionId\":\"") + id + "\",\"activeAlerts\":[" + alerts + "]}";
  };
  assert(shownAfter(around("19", "")) == RegionalDisplay::StaleActive);
  assert(shownAfter(around("154", "")) == RegionalDisplay::StaleActive);
  // The number and the kind of a place have to agree.
  assert(shownAfter(item("75", "Community", "ARTILLERY")) == RegionalDisplay::StaleActive);
  // Records of the own place that do not count still allow the clear.
  assert(shownAfter(item("75", "District", "ARTILLERY")) == RegionalDisplay::Clear);
  assert(shownAfter(item("14", "State", "ARTILLERY")) == RegionalDisplay::Clear);
  assert(shownAfter(around("75", "")) == RegionalDisplay::Clear);
  assert(shownAfter("") == RegionalDisplay::Clear);

  const auto good = [&](const std::string& record) {
    RegionalChoice choice(14, "");
    choice.dayAgo = kDayAgo;
    RegionalFrame frame;
    return read<SirenParser>("[" + record + "]", choice, frame);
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

// The address of the short answer: a region or a district.
void testUrl() {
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

// The city of Kyiv, where siren.pp.ua stands in for Kyiv Digital: a real record
// of 28 December 2026. Only this place may be in the answer.
void testKyiv() {
  const std::string record = R"({"regionId":"31","regionType":"State","regionName":"м. Київ",)"
      R"("regionEngName":"Kyiv","lastUpdate":"2026-12-28T00:03:37.325806Z","activeAlerts":[)"
      R"({"regionId":"31","regionType":"State","type":"AIR","lastUpdate":"2026-12-28T00:03:36.455171Z",)"
      R"("activeAlertLevels":[{"alertLevel":"Yellow","reason":"","createdAt":"2026-12-28T00:03:37.325855Z"}]}]})";
  const RegionalChoice kyiv(31, "");
  RegionalFrame frame;
  assert(read<SirenParser>("[" + record + "]", kyiv, frame));
  assert(frame.evidence == RegionalEvidence::Warning && frame.matched == 1);
  frame = RegionalFrame();
  assert(read<SirenParser>("[]", kyiv, frame) && frame.evidence == RegionalEvidence::Unknown);
  // Bila Tserkva district of Kyiv region is another place.
  std::string other = record;
  for (size_t at; (at = other.find("\"31\"")) != std::string::npos;) other.replace(at, 4, "\"73\"");
  assert(!read<SirenParser>("[" + other + "]", kyiv, frame));
}

int main() {
  testDistrictNumbers();
  testSameAsNeptun();
  testPlaces();
  testOldestCommunity();
  testRefused();
  testUrl();
  testDamagedCommunity();
  testRepeat();
  testKyiv();
  std::puts("PASS: siren.pp.ua: same alerts as NEPTUN, damaged lists refused");
}
