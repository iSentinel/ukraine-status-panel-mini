// Host test of the world clock with many different sets of cities, also
// with the panel itself in another country (MiniWorldClock.h,
// MiniZoneOffset.h).
//
// tests/test_world_clock.cpp checks the parts one by one with a few zones.
// This test takes every zone the web page can give the panel and checks
// the time the panel would show against the real time zone database of
// the computer (/usr/share/zoneinfo):
//
//   1. Every rule of the page's zone list (TZMAP in src/webui.html) and
//      every rule in tests/world_zones.json (zones found with the city
//      search) is taken by the panel and gives the right offset every
//      quarter hour for a whole year from 15 January 2027.
//   2. Each set of clocks in tests/world_zones.json, with the panel's own
//      zone of that set, shows the right hours, minutes and "+1" / "-1"
//      day marks every hour of that year. What must be shown is counted
//      here from the real offsets with plain numbers, not with the panel's
//      code. One set (the panel on UTC+14, a clock on UTC-11) must show
//      "-2", the opposite set "+2". Zones that zone databases of different
//      age disagree on ("divergent" in the file) are named, not checked.
//   3. Every city name the page saves for these zones can be drawn by the
//      screen fonts (no letter is missing) and fits its tile without being
//      cut; the widest time with a "+2" mark fits as well.
//
// The rules of tests/world_zones.json come from the page (checked by
// tests/world_clock_sets.cjs), so the two tests together check the whole
// way from a found place to the time on the screen.
//
// Build and run from the project folder (tools/run_host_tests.py does the
// same; the folder with ArduinoJson.h 7.4.3 is given with -I):
//   g++ -std=c++17 -I src -I /tmp/aj tests/test_world_clock_sets.cpp -o /tmp/t
//   /tmp/t
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <ArduinoJson.h>
#include "MiniFont.h"
#include "MiniSmoothFont.h"
#include "MiniWorldClock.h"
#include "MiniZoneOffset.h"
using namespace uspmini;

namespace {

int failed = 0;

// Count a failed check and say which one it was.
void check(const std::string& what, bool ok) {
  if (ok) return;
  ++failed;
  std::printf("FAIL: %s\n", what.c_str());
}

// The checked year starts on 15 January 2027, 00:00 UTC (the day the page
// worked out the rules of tests/world_zones.json) and is walked in quarter
// hours: every change of summer time falls on one.
constexpr time_t kStart = 1799971200;
constexpr int kQuarters = 365 * 96;
// The panel's own zone while nothing else is asked (as on the panel).
std::string g_home = "UTC0";

// Whole text of a file of the project ("" when it cannot be read).
std::string readFile(const char* path) {
  std::ifstream file(path);
  std::stringstream text;
  text << file.rdbuf();
  return text.str();
}

// A moment as "2027-03-26 00:00 UTC", for messages.
std::string utcText(time_t t) {
  tm utc{};
  gmtime_r(&t, &utc);
  char text[32];
  std::strftime(text, sizeof text, "%Y-%m-%d %H:%M UTC", &utc);
  return text;
}

// Switch the C library to the time zone `tz` (a POSIX rule, or ":Area/City"
// for a zone of the computer's database).
void useZone(const std::string& tz) {
  setenv("TZ", tz.c_str(), 1);
  tzset();
}

// Offset of `rule` at `now`, worked out as Clock.cpp does it on the panel:
// switch to the rule for a moment, then back to the panel's own zone.
bool panelOffset(const char* rule, time_t now, long& offset) {
  useZone(rule);
  tm there{}, utc{};
  localtime_r(&now, &there);
  gmtime_r(&now, &utc);
  useZone(g_home);
  offset = tmOffset(there, utc);
  return true;
}

// Offsets of the real zone `zone` (such as "Asia/Tehran") for every
// quarter hour of the checked year, from the computer's zone database.
std::vector<long> realOffsets(const std::string& zone) {
  std::vector<long> out;
  const std::string file = "/usr/share/zoneinfo/" + zone;
  if (!std::ifstream(file)) {
    check("the zone database of this computer has no " + zone, false);
    return out;
  }
  useZone(":" + zone);
  for (int q = 0; q < kQuarters; ++q) {
    const time_t now = kStart + q * 900L;
    tm there{}, utc{};
    localtime_r(&now, &there);
    gmtime_r(&now, &utc);
    out.push_back(tmOffset(there, utc));
  }
  useZone(g_home);
  return out;
}

// Zones and rules: the page's zone list and the zones of world_zones.json.
struct Zones {
  std::map<std::string, std::string> rules;    // zone -> POSIX rule
  std::map<std::string, std::string> labels;   // zone -> name saved by the page
  JsonDocument fixture;                        // tests/world_zones.json
};

// The zone list of the web page: 'Europe/Kyiv':'EET-2EEST,...' pairs of
// TZMAP. The page suggests the last part of the zone name as the city name
// ("America/New_York" -> "New York"), cut to 12 characters.
void readPageZones(Zones& z) {
  const std::string page = readFile("src/webui.html");
  const size_t from = page.find("var TZMAP=");
  check("src/webui.html has the zone list TZMAP", from != std::string::npos);
  if (from == std::string::npos) return;
  const std::string map = page.substr(from, page.find("};", from) - from);
  const std::regex pair("'([A-Za-z_/]+)':'([^']*)'");
  for (auto it = std::sregex_iterator(map.begin(), map.end(), pair);
       it != std::sregex_iterator(); ++it) {
    const std::string zone = (*it)[1];
    if (zone == "UTC") continue;
    std::string city = zone.substr(zone.rfind('/') + 1);
    for (char& c : city) c = c == '_' ? ' ' : c;
    z.rules[zone] = (*it)[2];
    z.labels[zone] = city.substr(0, 12);
  }
  check("the page lists over 40 zones", z.rules.size() > 40);
}

// The zones found with the city search, from tests/world_zones.json.
void readFixtureZones(Zones& z) {
  const std::string text = readFile("tests/world_zones.json");
  check("tests/world_zones.json can be read", !deserializeJson(z.fixture, text));
  for (JsonObjectConst entry : z.fixture["zones"].as<JsonArrayConst>()) {
    const std::string zone = entry["zone"].as<const char*>();
    check(zone + " is listed only once", !z.rules.count(zone));
    z.rules[zone] = entry["posix"].as<const char*>();
    z.labels[zone] = entry["label"].as<const char*>();
  }
  check("tests/world_zones.json lists zones", z.fixture["zones"].size() > 10);
}

// 1. The panel takes the rule of `zone` and, with its remembered offsets,
//    follows the real zone every quarter hour of the year.
void checkRule(const std::string& zone, const std::string& rule) {
  check(zone + ": the panel takes the rule " + rule, quarterHourRule(rule.c_str()));
  const std::vector<long> real = realOffsets(zone);
  ZoneOffsets kept;
  for (size_t q = 0; q < real.size(); ++q) {
    const time_t now = kStart + long(q) * 900;
    long offset = 0;
    kept.get(rule.c_str(), now, offset, panelOffset);
    if (offset != real[q]) {
      check(zone + " at " + utcText(now) + ": the panel is " + std::to_string(offset / 60) +
                " min from UTC, the real zone " + std::to_string(real[q] / 60) + " min",
            false);
      return;   // one message per zone is enough
    }
  }
}

// The time on the screen: local time from a UTC moment and an offset.
tm shifted(time_t now, long offset) {
  const time_t local = now + offset;
  tm out{};
  gmtime_r(&local, &out);
  return out;
}

// What one world clock shows: hours, minutes and the day mark.
struct Shown {
  int hour, minute, day;
  bool operator!=(const Shown& o) const {
    return hour != o.hour || minute != o.minute || day != o.day;
  }
};

// What the panel shows: its own code (dayShift) on its own readings.
Shown panelShows(const tm& home, const tm& there) {
  return {there.tm_hour, there.tm_min, dayShift(home, there)};
}

// What a clock must show, counted here from the real offsets with plain
// numbers only (no code of the panel): seconds since 1970 in each place,
// split into whole days and the time of day.
Shown mustShow(time_t now, long homeOffset, long thereOffset) {
  const long there = long(now) + thereOffset, home = long(now) + homeOffset;
  const int second = int(there % 86400);
  return {second / 3600, second % 3600 / 60, int(there / 86400 - home / 86400)};
}

// The panel's own time, as it reads it: the C library set to its rule.
tm panelHomeTime(time_t now) {
  tm home{};
  localtime_r(&now, &home);
  return home;
}

// Names of the clocks of one set; a set has one to four of them.
std::vector<std::string> clocksOf(JsonObjectConst set) {
  std::vector<std::string> clocks;
  for (JsonVariantConst c : set["clocks"].as<JsonArrayConst>()) clocks.push_back(c.as<const char*>());
  check("a set has one to four clocks", !clocks.empty() && clocks.size() <= size_t(kWorldClocks));
  return clocks;
}

// 2. One set: the panel's zone and its clocks, every hour of the year,
//    the way the panel works them out (all clocks share one memory of
//    offsets, as on the panel). Returns the day marks seen (-2..2).
std::set<int> checkSet(const Zones& z, JsonObjectConst set) {
  const std::string home = set["home"].as<const char*>();
  g_home = z.rules.at(home);
  useZone(g_home);
  const std::vector<std::string> clocks = clocksOf(set);
  std::map<std::string, std::vector<long>> real;
  for (const std::string& zone : clocks) real[zone] = realOffsets(zone);
  const std::vector<long> realHome = realOffsets(home);
  ZoneOffsets kept;
  std::set<int> marks;
  for (int q = 0; q < kQuarters; q += 4) {
    const time_t now = kStart + q * 900L;
    const tm homeTime = panelHomeTime(now);
    for (const std::string& zone : clocks) {
      long offset = 0;
      kept.get(z.rules.at(zone).c_str(), now, offset, panelOffset);
      const Shown panel = panelShows(homeTime, shifted(now, offset));
      if (panel != mustShow(now, realHome[q], real[zone][q])) {
        check(home + " -> " + zone + " at " + utcText(now) + ": wrong time or day mark", false);
        return marks;
      }
      marks.insert(panel.day);
    }
  }
  return marks;
}

// 2. Every set, and what the sets must cover together: one, two, three
//    and four clocks, and the day marks "+2" and "-2" in the sets that
//    name them ("mustShow"), each from its own pair of far apart zones.
int checkSets(const Zones& z) {
  std::set<size_t> sizes;
  std::set<int> named;
  int sets = 0;
  for (JsonObjectConst set : z.fixture["sets"].as<JsonArrayConst>()) {
    const std::set<int> marks = checkSet(z, set);
    sizes.insert(set["clocks"].size());
    ++sets;
    if (set["mustShow"].isNull()) continue;
    const int mark = set["mustShow"].as<int>();
    named.insert(mark);
    check(set["home"].as<std::string>() + ": the day mark " + std::to_string(mark) + " shows up",
          marks.count(mark) == 1);
  }
  check("the sets have one, two, three and four clocks", sizes == std::set<size_t>{1, 2, 3, 4});
  check("one set must show \"+2\" and another \"-2\"", named == std::set<int>{-2, 2});
  return sets;
}

// Zones left out on purpose ("divergent" in world_zones.json) are not
// among the checked zones or in a set, and each says why it is left out.
void checkDivergent(const Zones& z) {
  check("world_zones.json names the zones left out", z.fixture["divergent"].size() > 0);
  for (JsonObjectConst entry : z.fixture["divergent"].as<JsonArrayConst>()) {
    const std::string zone = entry["zone"] | "";
    check(zone + ": a zone left out has a reference and what was seen",
          !zone.empty() && entry["reference"].is<const char*>() && entry["seen"].is<const char*>());
    check(zone + ": a zone left out is not checked as well", !z.rules.count(zone));
  }
}

// The version of the computer's zone database, for the test's output
// ("unknown" when the computer does not say).
std::string zoneDatabaseVersion() {
  std::ifstream file("/usr/share/zoneinfo/tzdata.zi");
  std::string line;
  std::getline(file, line);   // "# version 2026e"
  const size_t at = line.find("version ");
  return at == std::string::npos ? "unknown" : line.substr(at + 8);
}

// True when `font` has a picture for the character `cp`.
bool hasGlyph(const SmoothFont& font, uint16_t cp) {
  for (uint16_t i = 0; i < font.count; ++i)
    if (font.glyphs[i].cp == cp) return true;
  return false;
}

// Width of `text` in points, the way smoothWidth() in MiniSmoothText.cpp
// counts it: the sum of the characters' advances. Missing characters are
// reported by hasGlyph() checks instead.
int textWidth(const SmoothFont& font, const char* text) {
  int width = 0;
  while (*text) {
    const uint16_t cp = nextGlyph(text);
    for (uint16_t i = 0; i < font.count; ++i)
      if (font.glyphs[i].cp == cp) width += font.glyphs[i].advance;
  }
  return width;
}

// 3. A city name: every letter is in both fonts the tile can use, and the
//    name fits the tile at least in the small font (so it is never cut).
void checkLabel(const std::string& zone, const std::string& label) {
  const char* text = label.c_str();
  while (*text) {
    const uint16_t cp = nextGlyph(text);
    check(zone + ": the screen fonts can draw every letter of \"" + label + "\"",
          hasGlyph(kSmoothText, cp) && hasGlyph(kSmoothSmall, cp));
  }
  constexpr int kRoom = kWorldTileW - 8;   // as worldLabel() in MiniMode.cpp
  check(zone + ": \"" + label + "\" fits its tile",
        textWidth(kSmoothSmall, label.c_str()) <= kRoom);
}

// 3. The widest time and day mark fit the tile: the widest digit in every
//    place of "00:00", then "-2" (worldTime() in MiniMode.cpp).
void checkTimeWidth() {
  int widest = 0;
  for (char digit = '0'; digit <= '9'; ++digit) {
    const char one[2] = {digit, 0};
    if (textWidth(kSmoothMid, one) > widest) widest = textWidth(kSmoothMid, one);
  }
  const int time = 4 * widest + textWidth(kSmoothMid, ":");
  const int mark = 4 + std::max(textWidth(kSmoothSmall, "+2"), textWidth(kSmoothSmall, "-2"));
  check("the widest time with a day mark fits the tile", time + mark <= kWorldTileW - 4);
}

}  // namespace

int main() {
  Zones z;
  readPageZones(z);
  readFixtureZones(z);
  for (const auto& [zone, rule] : z.rules) {
    checkRule(zone, rule);
    checkLabel(zone, z.labels[zone]);
  }
  checkDivergent(z);
  const int sets = checkSets(z);
  checkTimeWidth();
  std::printf("%s: %u zones over a year, %d sets of clocks, zone database %s\n",
              failed ? "SOME CHECKS FAILED" : "PASS", unsigned(z.rules.size()), sets,
              zoneDatabaseVersion().c_str());
  return failed ? 1 : 0;
}
