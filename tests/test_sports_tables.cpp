// Tables and matches of the sports screen: the file reader, the choice of
// the view and the addresses (src/MiniSportsTables.h).
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_sports_tables.cpp
#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include "MiniSportsTables.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

constexpr int64_t kNow = 1800003600;   // an hour after the files were made
static const char kTable[] = R"({"n":"2026","rows":[["Norris","423"],["Russell","319.5"]]})";

template <class T>
static bool parse(const std::string& body, T& out, bool (*read)(JsonVariantConst, int64_t, T&),
                  int64_t now = kNow) {
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  return read(doc.as<JsonVariantConst>(), now, out);
}
static bool f1(const std::string& race, const std::string& head = R"("v":1,"t":1800000000)") {
  F1Tables out;
  return parse("{" + head + ",\"race\":" + race + ",\"drivers\":" + kTable + ",\"teams\":" +
               kTable + "}", out, parseF1Tables);
}
static bool football(const std::string& matches, FootballBoard& out) {
  return parse(R"({"v":1,"t":1800000000,"table":{"n":"2026/27","rows":[]},"m":)" + matches + "}",
               out, parseFootball);
}
static bool badMatches(const std::string& matches) {
  FootballBoard out;
  return !football(matches, out);
}

static void testF1() {
  F1Tables t;
  check("a good file is read", parse(std::string(R"({"v":1,"t":1800000000,"race":)") + kTable +
        ",\"drivers\":" + kTable + ",\"teams\":" + kTable + "}", t, parseF1Tables) &&
        t.at == 1800000000 && t.drivers.count == 2 && !strcmp(t.drivers.title, "2026") &&
        !strcmp(t.race.rows[0].name, "Norris") && !strcmp(t.teams.rows[1].value, "319.5"));
  check("another version", !f1(kTable, R"("v":2,"t":1800000000)"));
  check("no time", !f1(kTable, R"("v":1)"));
  check("a file from the future", !f1(kTable, R"("v":1,"t":1800100000)"));
  check("no race table", !f1("null"));
  check("no rows", !f1(R"({"n":"X"})"));
  check("an empty table is good", f1(R"({"n":"X","rows":[]})"));
  check("no title", !f1(R"({"n":"","rows":[]})"));
  check("six rows", !f1(R"({"n":"X","rows":[["a","1"],["a","1"],["a","1"],["a","1"],["a","1"],["a","1"]]})"));
  check("a row of one field", !f1(R"({"n":"X","rows":[["a"]]})"));
  check("a value that is a number", !f1(R"({"n":"X","rows":[["a",5]]})"));
  check("the longest name fits", f1(R"({"n":"X","rows":[["1234567890123456","1"]]})"));
  check("a longer name", !f1(R"({"n":"X","rows":[["12345678901234567","1"]]})"));
  check("letters the font lacks", !f1("{\"n\":\"X\",\"rows\":[[\"H\u00fclk\",\"1\"]]}"));
}

static void testFootball() {
  FootballBoard b;
  check("results and planned matches are read",
        football(R"([[1799990000,"Shakhtar","Milan",2,1],[1800090000,"Real","PSG"]])", b) &&
        b.count == 2 && b.matches[0].over && b.matches[0].goals[0] == 2 &&
        b.matches[0].goals[1] == 1 && !b.matches[1].over && !strcmp(b.matches[1].away, "PSG"));
  FootballBoard none;
  check("no matches is good", football("[]", none) && none.count == 0);
  check("no list", badMatches("null"));
  check("five matches", badMatches(R"([[1800000001,"a","b"],[1800000002,"a","b"],[1800000003,"a","b"],[1800000004,"a","b"],[1800000005,"a","b"]])"));
  check("not in order", badMatches(R"([[1800090000,"a","b"],[1799990000,"a","b"]])"));
  check("goals of one team", badMatches(R"([[1799990000,"a","b",1]])"));
  check("goals below zero", badMatches(R"([[1799990000,"a","b",1,-1]])"));
  check("goals above the limit", badMatches(R"([[1799990000,"a","b",100,0]])"));
  check("a start years away", badMatches(R"([[1900000000,"a","b"]])"));
  check("no start", badMatches(R"([[0,"a","b"]])"));
}

static void testViews() {
  const uint8_t matches = sportsViewBit(SportsView::Matches);
  const uint8_t league = sportsViewBit(SportsView::League);
  const uint8_t ua = uint8_t(Football::UkraineInEurope);
  check("limits of the settings", validSportsViews(1) && validSportsViews(127) &&
        !validSportsViews(0) && !validSportsViews(128) && validFootball(5) && !validFootball(6) &&
        !validFootball(-1));
  check("Ukrainian clubs have no table", shownSportsViews(league, ua) == matches &&
        shownSportsViews(league | 1, ua) == (matches | 1) && shownSportsViews(league, 0) == league);
  check("reminders before a race", validSportsRemind(0) && validSportsRemind(15) &&
        validSportsRemind(30) && validSportsRemind(60) && !validSportsRemind(10) &&
        !validSportsRemind(-15) && !validSportsRemind(120));
  const uint8_t events = sportsViewBit(SportsView::Events);
  check("the owner's events need no file", shownSportsViews(events, 0) == events && !sportsFiles(events));
  check("each view asks only its file", sportsFiles(1) == 1 && sportsFiles(2) == 2 &&
        sportsFiles(4 | 8) == 2 && sportsFiles(16) == 4 && sportsFiles(63) == 7 && !sportsFiles(0));
}

static void testTurns() {
  SportsTurns turns;
  const uint8_t views = 1 | 4 | 16;   // calendar, drivers, matches
  uint32_t now = 0xFFFFF000u;         // millis() starts from 0 again meanwhile
  check("the first chosen view first", turns.update(now, true, 15000, views) == SportsView::Calendar);
  check("it stays for the turn", turns.update(now + 14999, true, 15000, views) == SportsView::Calendar);
  turns.update(now + 15000, false, 15000, views);
  check("the next view when the screen comes again",
        turns.update(now + 60000, true, 15000, views) == SportsView::Drivers);
  check("the only screen changes its view after a turn",
        turns.update(now + 75000, true, 15000, views) == SportsView::Matches);
  check("a view switched off is left at once",
        turns.update(now + 75001, true, 15000, 1 | 4) == SportsView::Calendar);
  check("one view stays", turns.update(now + 99000, true, 15000, 1) == SportsView::Calendar);
}

static void testAddresses() {
  char url[kSportsUrlBytes];
  sportsTablesUrl(SportsFile::F1, 3, url);
  check("address of the Formula 1 tables", std::string(url) == USP_SPORTS_BASE "f1-tables.json");
  sportsTablesUrl(SportsFile::Football, 3, url);
  check("the longest address fits", std::string(url) == USP_SPORTS_BASE "football-uecl.json");
}

// Files that the collector wrote in its own test (tests/test_sports_tables.py):
// both sides agree on the format.
static std::string sample(const char* name) {
  std::ifstream in(std::string(__FILE__).substr(0, std::string(__FILE__).rfind('/')) +
                   "/samples/" + name);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}
static void testSamples() {
  F1Tables t;
  FootballBoard b;
  check("f1-tables.json of the collector", parse(sample("f1-tables.json"), t, parseF1Tables, 1800000000) &&
        t.race.count == 3);
  check("football-ucl.json of the collector",
        parse(sample("football-ucl.json"), b, parseFootball, 1800000000) && b.count == 4 && b.table.count == 5);
}

int main() {
  testF1();
  testFootball();
  testViews();
  testTurns();
  testAddresses();
  testSamples();
  if (failed) std::printf("%d checks failed\n", failed);
  else std::puts("all checks passed");
  return failed ? 1 : 0;
}
