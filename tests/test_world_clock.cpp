// Host test of the world clock screen: tile layout, the "+1 / -1" day
// mark, and the time of other zones (MiniWorldClock.h, MiniZoneOffset.h).
//
// The zone offsets are worked out here the way Clock.cpp does it on the
// panel: switch the C library to the zone's POSIX rule for a moment, read
// local and UTC time, and switch back. Summer time changes, half and
// quarter hour zones and the change of date are checked.
//
// Build and run from the project folder (tools/run_host_tests.py does the
// same; the folder with ArduinoJson.h 7.4.3 is given with -I):
//   g++ -std=c++17 -I src -I /tmp/aj tests/test_world_clock.cpp -o /tmp/t && /tmp/t
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include "MiniWorldClock.h"
#include "MiniZoneClockJson.h"
#include "MiniZoneOffset.h"
using namespace uspmini;

namespace {

// A moment given as UTC date and time.
time_t utcAt(int year, int month, int day, int hour, int minute, int second) {
  tm t{};
  t.tm_year = year - 1900;
  t.tm_mon = month - 1;
  t.tm_mday = day;
  t.tm_hour = hour;
  t.tm_min = minute;
  t.tm_sec = second;
  return timegm(&t);
}

// Offset of `rule` at `now`, worked out as Clock.cpp does it. The test's
// own zone is put back afterwards.
bool libcOffset(const char* rule, time_t now, long& offset) {
  const char* old = getenv("TZ");
  const std::string home = old ? old : "UTC0";
  setenv("TZ", rule, 1);
  tzset();
  tm there{}, utc{};
  localtime_r(&now, &there);
  gmtime_r(&now, &utc);
  setenv("TZ", home.c_str(), 1);
  tzset();
  offset = tmOffset(there, utc);
  return true;
}

long offsetOf(const char* rule, time_t now) {
  long offset = 0;
  assert(libcOffset(rule, now, offset));
  return offset;
}

constexpr const char* kKyiv = "EET-2EEST,M3.5.0/3,M10.5.0/4";
constexpr const char* kNewYork = "EST5EDT,M3.2.0,M11.1.0";
constexpr const char* kAdelaide = "ACST-9:30ACDT,M10.1.0,M4.1.0/3";
constexpr const char* kKathmandu = "<+0545>-5:45";
constexpr const char* kAuckland = "NZST-12NZDT,M9.5.0,M4.1.0/3";

// Summer time starts and ends at the right moment, also in a +9:30 zone,
// and a +5:45 zone is 5 h 45 min ahead.
void offsets() {
  // Kyiv: summer time from 29 March 2026, 01:00 UTC.
  assert(offsetOf(kKyiv, utcAt(2026, 3, 29, 0, 59, 59)) == 2 * 3600);
  assert(offsetOf(kKyiv, utcAt(2026, 3, 29, 1, 0, 0)) == 3 * 3600);
  // New York: from 8 March 2026, 07:00 UTC (02:00 local).
  assert(offsetOf(kNewYork, utcAt(2026, 3, 8, 6, 59, 59)) == -5 * 3600);
  assert(offsetOf(kNewYork, utcAt(2026, 3, 8, 7, 0, 0)) == -4 * 3600);
  // Adelaide: from 4 October 2026, 02:00 local = 3 October, 16:30 UTC.
  assert(offsetOf(kAdelaide, utcAt(2026, 10, 3, 16, 29, 59)) == 9 * 3600 + 1800);
  assert(offsetOf(kAdelaide, utcAt(2026, 10, 3, 16, 30, 0)) == 10 * 3600 + 1800);
  assert(offsetOf(kKathmandu, utcAt(2026, 12, 16, 12, 0, 0)) == 5 * 3600 + 45 * 60);
  // New Year's Eve: Auckland is already in the next year.
  const time_t eve = utcAt(2026, 12, 31, 12, 0, 0);
  assert(offsetOf(kAuckland, eve) == 13 * 3600);
  assert(offsetOf("UTC0", eve) == 0);
}

// The day mark: +1 when that city already has the next day (also across
// the new year), -1 when it still has the previous day.
void dayMarks() {
  const time_t eve = utcAt(2026, 12, 31, 12, 0, 0);
  tm home{}, there{};
  time_t at = eve + 2 * 3600;   // Kyiv in winter
  gmtime_r(&at, &home);
  at = eve + offsetOf(kAuckland, eve);
  gmtime_r(&at, &there);
  assert(dayShift(home, there) == 1);
  assert(dayShift(there, home) == -1);
  assert(dayShift(home, home) == 0);
  // 01:30 in Kyiv is still the previous evening in New York.
  const time_t night = utcAt(2026, 12, 16, 23, 30, 0);
  at = night + 2 * 3600;
  gmtime_r(&at, &home);
  at = night + offsetOf(kNewYork, night);
  gmtime_r(&at, &there);
  assert(dayShift(home, there) == -1);
  // UTC+14 and UTC-12 on New Year's Eve: two days apart.
  const time_t late = utcAt(2026, 12, 31, 11, 30, 0);
  at = late + offsetOf("<+14>-14", late);   // 1 January 2027, 01:30
  gmtime_r(&at, &there);
  at = late + offsetOf("<-12>12", late);    // 30 December 2026, 23:30
  gmtime_r(&at, &home);
  assert(there.tm_year == 127 && home.tm_mday == 30);
  assert(dayShift(home, there) == 2 && dayShift(there, home) == -2);
  // Across the end of a leap year: 31.12.2028 and 1.1.2029.
  tm a{}, b{};
  a.tm_year = 128; a.tm_yday = 365;
  b.tm_year = 129; b.tm_yday = 0;
  assert(dayShift(a, b) == 1);
}

// Each zone is worked out once per quarter hour; up to five zones are kept,
// and a sixth one replaces the zone used longest ago. A zone is known by
// the place of its rule, and forget() drops everything.
void offsetMemory() {
  ZoneOffsets kept;
  int asked = 0;
  auto counting = [&asked](const char* rule, time_t now, long& offset) {
    ++asked;
    return libcOffset(rule, now, offset);
  };
  const time_t start = utcAt(2026, 3, 29, 0, 45, 0);   // quarter before Kyiv's change
  long offset = 0;
  assert(kept.get(kKyiv, start, offset, counting) && offset == 2 * 3600 && asked == 1);
  assert(kept.get(kKyiv, start + 899, offset, counting) && offset == 2 * 3600 && asked == 1);
  // The next quarter starts with summer time: worked out again.
  assert(kept.get(kKyiv, start + 900, offset, counting) && offset == 3 * 3600 && asked == 2);
  const char* rules[] = {kNewYork, kAdelaide, kKathmandu, kAuckland};
  for (const char* rule : rules) assert(kept.get(rule, start + 900, offset, counting));
  assert(asked == 6);
  for (const char* rule : rules) assert(kept.get(rule, start + 901, offset, counting));
  assert(kept.get(kKyiv, start + 901, offset, counting) && asked == 6);
  // A sixth zone pushes out New York, the one used longest ago.
  assert(kept.get("UTC0", start + 902, offset, counting) && asked == 7);
  assert(kept.get(kKyiv, start + 903, offset, counting) && asked == 7);
  assert(kept.get(kNewYork, start + 903, offset, counting) && asked == 8);
  // A zone that cannot be worked out is not kept.
  auto failing = [](const char*, time_t, long&) { return false; };
  assert(!kept.get("XYZ-1", start + 904, offset, failing));
  assert(kept.get("XYZ-1", start + 904, offset, counting) && asked == 9);
}

// Two clocks with rules of the same text are two zones; a rule changed in
// its place (new settings) is worked out again after forget().
void offsetIdentity() {
  ZoneOffsets kept;
  int asked = 0;
  auto counting = [&asked](const char* rule, time_t now, long& offset) {
    ++asked;
    return libcOffset(rule, now, offset);
  };
  const time_t now = utcAt(2026, 12, 16, 12, 0, 0);
  char first[49] = "JST-9", second[49] = "JST-9";
  long offset = 0;
  assert(kept.get(first, now, offset, counting) && offset == 9 * 3600);
  assert(kept.get(second, now, offset, counting) && asked == 2);
  strcpy(first, kKathmandu);   // the settings were changed
  kept.forget();
  assert(kept.get(first, now, offset, counting) && offset == 5 * 3600 + 45 * 60 && asked == 3);
}

// Only rules whose offsets and change times are whole quarter hours are
// taken: for them the remembered offsets are always right.
void ruleChecks() {
  for (const char* good : {"", "UTC0", "EST5", "IST-5:30", kKyiv, kNewYork, kAdelaide,
                           kKathmandu, kAuckland, "<-03>3", "<+0330>-3:30",
                           "EST5EDT", "<-01>1<+00>,M3.5.0/0,M10.5.0/1",
                           "<-02>2<-01>,M3.5.0/-1,M10.5.0/0", "AAA3BBB,J60/2:30,300/2",
                           "CST6CDT,M3.2.0/2:00:00,M11.1.0/2:00:00", "<+14>-14", "<-12>12",
                           "<-11>11<-10>,M3.2.0,M11.1.0"}) {
    if (!quarterHourRule(good)) fprintf(stderr, "refused: %s\n", good);
    assert(quarterHourRule(good));
  }
  for (const char* bad : {"EST", "ES5", "5", "EST5:20", "EST5:30:10", "<+0545>-5:44",
                          "EST5EDT,M3.2.0/2:10,M11.1.0", "EST5EDT,M13.2.0,M11.1.0",
                          "EST5EDT,M3.6.0,M11.1.0", "EST5EDT,M3.2.7,M11.1.0",
                          "EST5EDT,M3.2.0", "EST5EDT,M3.2.0,M11.1.0,", "EST5 EDT",
                          "EST25", "<+05", "<+5>-5", "EST5EDT,J0,J300",
                          "EST5EDT,M3.2.0/168,M11.1.0", "EST5x",
                          "<+1445>-14:45", "<-13>13", "AAA24:45", "<+14>-14<+15>",
                          "<+14>-14<+15>,M3.2.0,M11.1.0", "<-12>12<-11>13"}) {
    if (quarterHourRule(bad)) fprintf(stderr, "taken: %s\n", bad);
    assert(!quarterHourRule(bad));
  }
}

// Every rule of the web page's zone list is one the panel takes.
void pageRules() {
  std::ifstream file("src/webui.html");
  assert(file);
  std::stringstream text;
  text << file.rdbuf();
  const std::string page = text.str();
  const size_t from = page.find("var TZMAP=");
  assert(from != std::string::npos);
  const std::string map = page.substr(from, page.find("};", from) - from);
  const std::regex pair("'([A-Za-z_/]+)':'([^']*)'");
  int count = 0;
  for (auto it = std::sregex_iterator(map.begin(), map.end(), pair); it != std::sregex_iterator(); ++it) {
    const std::string rule = (*it)[2];
    if (!quarterHourRule(rule.c_str())) printf("page rule refused: %s\n", rule.c_str());
    assert(quarterHourRule(rule.c_str()));
    ++count;
  }
  assert(count > 40);
}

// The settings JSON: a list of up to four clocks, taken whole or not at all.
void jsonLists() {
  ZoneClock clocks[kWorldClocks]{};
  strcpy(clocks[0].posix, "JST-9");
  strcpy(clocks[0].label, "ТОКІО");
  auto read = [&clocks](const char* text) {
    JsonDocument doc;
    assert(!deserializeJson(doc, text));
    return readWorldClockList(doc.as<JsonVariantConst>(), clocks);
  };
  const char* refused[] = {
      "null", "{}", "[1]", "[{}]",
      R"([{"tz":"Asia/Tokyo","tzPosix":"JST-9"}])",                          // no label
      R"([{"tz":"A","tzPosix":"JST-9:10","label":"X"}])",                     // not a quarter hour
      R"([{"tz":"A","tzPosix":"JST-9","label":""}])",                   // control character
      R"([{"tz":"A b","tzPosix":"JST-9","label":"X"}])",                      // space in the name
      R"([{"tz":"A","tzPosix":"JST-9","label":"1234567890123456789012345678901234567"}])",
      R"([{"tz":"","tzPosix":"","label":""},{"tz":"","tzPosix":"","label":""},
          {"tz":"","tzPosix":"","label":""},{"tz":"","tzPosix":"","label":""},
          {"tz":"","tzPosix":"","label":""}])",                                // five clocks
      R"([{"tz":"Europe/Warsaw","tzPosix":"CET-1CEST,M3.5.0,M10.5.0/3","label":"ВАРШАВА"},
          {"tz":"X","tzPosix":"BAD","label":"X"}])"};                         // one bad of two
  for (const char* text : refused) {
    assert(!read(text));
    assert(strcmp(clocks[0].posix, "JST-9") == 0 && strcmp(clocks[0].label, "ТОКІО") == 0);
    assert(worldClockCount(clocks) == 1);
  }
  assert(read(R"([{"tz":"Europe/Warsaw","tzPosix":"CET-1CEST,M3.5.0,M10.5.0/3","label":"ВАРШАВА"},
                  {"tz":"Asia/Kathmandu","tzPosix":"<+0545>-5:45","label":"КАТМАНДУ"}])"));
  assert(worldClockCount(clocks) == 2 && strcmp(clocks[1].label, "КАТМАНДУ") == 0);
  assert(strcmp(clocks[0].tz, "Europe/Warsaw") == 0);
  assert(read("[]") && worldClockCount(clocks) == 0 && !clocks[0].label[0]);
  // The second clock uses the same check: an older saved rule that is not
  // in whole quarter hours is refused (on start-up the clock is then off).
  JsonDocument doc;
  assert(!deserializeJson(doc, R"({"tz":"X","tzPosix":"AAA-2:10","label":"X"})"));
  const ZoneClock sizes{};
  assert(!validZone(sizes.tz, sizes.posix, sizes.label, doc.as<JsonObjectConst>()));
}

// Tiles: inside the screen, above the alert footer, never on top of each
// other, and a lone tile in a row is in the middle.
void tiles() {
  for (int count = 1; count <= kWorldClocks; ++count) {
    for (int i = 0; i < count; ++i) {
      const WorldTile a = worldTile(i, count);
      assert(a.x >= 4 && a.x + kWorldTileW <= 236);
      assert(a.y >= kWorldTop && a.y + kWorldTileH <= 200);
      for (int j = 0; j < i; ++j) {
        const WorldTile b = worldTile(j, count);
        const bool apart = a.x >= b.x + kWorldTileW || b.x >= a.x + kWorldTileW ||
                           a.y >= b.y + kWorldTileH || b.y >= a.y + kWorldTileH;
        assert(apart);
      }
    }
  }
  assert(worldTile(0, 1).x == (240 - kWorldTileW) / 2);
  assert(worldTile(2, 3).x == (240 - kWorldTileW) / 2);
  assert(worldTile(0, 2).y == worldTile(1, 2).y);
  assert(worldTile(3, 4).x == kWorldRight && worldTile(3, 4).y > worldTile(1, 4).y);
}

// Clocks without a rule do not count.
void counting() {
  ZoneClock clocks[kWorldClocks]{};
  assert(worldClockCount(clocks) == 0);
  strcpy(clocks[1].posix, kKyiv);
  strcpy(clocks[3].posix, kNewYork);
  strcpy(clocks[2].label, "ЛОНДОН");   // a name without a zone is off
  assert(worldClockCount(clocks) == 2);
}

}  // namespace

int main() {
  setenv("TZ", kKyiv, 1);   // the panel's own zone; must stay as it is
  tzset();
  offsets();
  dayMarks();
  offsetMemory();
  offsetIdentity();
  ruleChecks();
  pageRules();
  jsonLists();
  tiles();
  counting();
  assert(strcmp(getenv("TZ"), kKyiv) == 0);
  printf("PASS: zone offsets, summer time, day marks, offset memory and identity, "
         "rule checks, page rules, JSON lists, tile layout\n");
}
