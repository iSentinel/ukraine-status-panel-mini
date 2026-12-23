// Sports screen: the file reader, the choice of the weekend, the next
// session and the countdown text (src/MiniSports.h).
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_sports.cpp
#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include "MiniSports.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// The time the files below were made, and the clock of most checks: one
// hour later.
constexpr uint32_t kMade = 1800000000;
constexpr int64_t kNow = int64_t(kMade) + 3600;

// A usual weekend (three practices) and a sprint weekend after it, as
// tools/sports_events.py writes them.
static const char kTwoWeekends[] =
    "{\"v\":1,\"t\":1800000000,\"f1\":["
    "{\"r\":1,\"n\":\"Australian GP\",\"s\":[[\"fp1\",1800100000],"
    "[\"fp2\",1800114400],[\"fp3\",1800186800],[\"q\",1800200400],"
    "[\"race\",1800278400]]},"
    "{\"r\":2,\"n\":\"Chinese GP\",\"s\":[[\"fp1\",1800700000],"
    "[\"sq\",1800714400],[\"spr\",1800786800],[\"q\",1800800400],"
    "[\"race\",1800878400]]}]}";

static bool parse(const std::string& body, SportsSchedule& out,
                  int64_t now = kNow) {
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  return parseSports(doc.as<JsonVariantConst>(), now, out);
}

// A file with one weekend whose sessions are `sessions` (a JSON list).
static std::string oneWeekend(const std::string& sessions,
                              const std::string& name = "\"Test GP\"",
                              const std::string& round = "3") {
  return "{\"v\":1,\"t\":1800000000,\"f1\":[{\"r\":" + round + ",\"n\":" + name +
         ",\"s\":" + sessions + "}]}";
}

static void testGoodFiles() {
  SportsSchedule s;
  check("a file of the collector is read", parse(kTwoWeekends, s) &&
        s.at == kMade && s.count == 2 && s.weekend[0].round == 1 &&
        std::strcmp(s.weekend[0].name, "Australian GP") == 0 &&
        s.weekend[0].count == 5 && s.weekend[0].start[4] == 1800278400u &&
        s.weekend[0].kind[4] == uint8_t(SportsSession::Race));
  check("a sprint weekend keeps its sprint sessions",
        s.weekend[1].kind[1] == uint8_t(SportsSession::SprintQualifying) &&
        s.weekend[1].kind[2] == uint8_t(SportsSession::Sprint));
  check("an empty list is good: no race planned between seasons",
        parse("{\"v\":1,\"t\":1800000000,\"f1\":[]}", s) && s.count == 0);
  check("a weekend of the race alone is read",
        parse(oneWeekend("[[\"race\",1800278400]]"), s) && s.weekend[0].count == 1);
  check("a name of 24 letters is read",
        parse(oneWeekend("[[\"race\",1800278400]]", "\"Abcdefghijklmnopqrstuvwx\""), s));
}

// Every file below is refused, and the schedule read before stays.
static void testBadFiles() {
  const std::string bad[] = {
      "{\"v\":2,\"t\":1800000000,\"f1\":[]}",                 // another format
      "{\"v\":1,\"f1\":[]}",                                   // no time
      "{\"v\":1,\"t\":1800200000,\"f1\":[]}",                  // made after tomorrow
      "{\"v\":1,\"t\":1800000000}",                            // no list
      oneWeekend("[]"),                                        // no session
      oneWeekend("[[\"q\",1800200400]]"),                      // no race at the end
      oneWeekend("[[\"race\",1800278400],[\"q\",1800200400]]"),  // race not last
      oneWeekend("[[\"q\",1800200400],[\"q\",1800200500],[\"race\",1800278400]]"),
      oneWeekend("[[\"q\",1800278400],[\"race\",1800278400]]"),  // same start
      oneWeekend("[[\"fp4\",1800200400],[\"race\",1800278400]]"),  // unknown kind
      oneWeekend("[[\"race\",\"1800278400\"]]"),               // time as text
      oneWeekend("[[\"race\",1800278400,1]]"),                 // three items
      oneWeekend("[[\"race\",1900000000]]"),                   // years away
      oneWeekend("[[\"race\",0]]"),                            // no time
      oneWeekend("[[\"race\",1800278400]]", "\"\""),           // empty name
      oneWeekend("[[\"race\",1800278400]]", "\"Abcdefghijklmnopqrstuvwxy\""),
      oneWeekend("[[\"race\",1800278400]]", "\"S\\u00e3o Paulo GP\""),  // not ASCII
      oneWeekend("[[\"race\",1800278400]]", "\"Test GP\"", "0"),   // round 0
      oneWeekend("[[\"race\",1800278400]]", "\"Test GP\"", "41"),  // round 41
      oneWeekend("[[\"fp1\",1800100000],[\"fp2\",1800114400],[\"fp3\",1800186800],"
                 "[\"sq\",1800190000],[\"q\",1800200400],[\"race\",1800278400]]"),
  };
  for (const std::string& body : bad) {
    SportsSchedule s;
    parse(kTwoWeekends, s);
    const bool refused = !parse(body, s) && s.count == 2 && s.at == kMade;
    check(("refused and the old schedule kept: " + body).c_str(), refused);
  }
  SportsSchedule s;
  const std::string three = std::string(kTwoWeekends).replace(
      sizeof(kTwoWeekends) - 3, 0,
      ",{\"r\":3,\"n\":\"Japanese GP\",\"s\":[[\"race\",1801478400]]}");
  check("three weekends are refused", !parse(three, s));
  const std::string swapped =
      "{\"v\":1,\"t\":1800000000,\"f1\":["
      "{\"r\":2,\"n\":\"B GP\",\"s\":[[\"race\",1800878400]]},"
      "{\"r\":1,\"n\":\"A GP\",\"s\":[[\"race\",1800278400]]}]}";
  check("weekends out of order are refused", !parse(swapped, s));
  // The second weekend fails after the first one has already been read.
  std::string lateFailure = kTwoWeekends;
  lateFailure.replace(lateFailure.find("Australian GP"), 13, "Different GP");
  lateFailure.replace(lateFailure.rfind("race"), 4, "q");
  check("late rejection preserves both published weekends",
        parse(kTwoWeekends, s) && !parse(lateFailure, s) && s.count == 2 &&
        !std::strcmp(s.weekend[0].name, "Australian GP") &&
        !std::strcmp(s.weekend[1].name, "Chinese GP") &&
        sportsRaceStart(s.weekend[1]) == 1800878400);
}

// tests/sports_sample.json is what tools/sports_events.py writes for two
// hand-made weekends (tests/test_sports_events.py checks that): the panel
// must read it.
static void testCollectorFile() {
  std::ifstream in("tests/sports_sample.json");
  std::stringstream text;
  text << in.rdbuf();
  SportsSchedule s;
  check("the file of the collector is read", parse(text.str(), s, 1804680000) &&
        s.count == 2 && std::strcmp(s.weekend[1].name, "Chinese GP") == 0 &&
        s.weekend[1].kind[2] == uint8_t(SportsSession::Sprint));
}

static void testAge() {
  check("a file of one hour is fresh", sportsAge(kNow, kMade) == RatesAge::Fresh);
  check("a file of three days is old",
        sportsAge(int64_t(kMade) + 3 * 86400, kMade) == RatesAge::Stale);
  check("a file of two weeks is still shown as old",
        sportsAge(int64_t(kMade) + 14 * 86400, kMade) == RatesAge::Stale);
}

static void testShownWeekend() {
  SportsSchedule s;
  parse(kTwoWeekends, s);
  const int64_t race = 1800278400;
  check("before the first race its weekend is shown",
        sportsShownWeekend(s, kNow) == &s.weekend[0]);
  check("the weekend stays for three hours after the race start",
        sportsShownWeekend(s, race + 3 * 3600 - 1) == &s.weekend[0]);
  check("then the next weekend is shown",
        sportsShownWeekend(s, race + 3 * 3600) == &s.weekend[1]);
  check("after the last weekend nothing is shown",
        sportsShownWeekend(s, 1800878400 + 3 * 3600) == nullptr);
  SportsSchedule none;
  check("an empty file shows nothing", sportsShownWeekend(none, kNow) == nullptr);
}

static void testNextSession() {
  SportsSchedule s;
  parse(kTwoWeekends, s);
  const SportsWeekend& w = s.weekend[0];
  check("the first practice is next on Thursday", sportsNextSession(w, kNow) == 0);
  check("at its start the next one is the second practice",
        sportsNextSession(w, 1800100000) == 1);
  check("one second before the race the race is next",
        sportsNextSession(w, 1800278399) == 4);
  check("once the race started no session is next",
        sportsNextSession(w, 1800278400) == -1);
}

static std::string countdown(int64_t seconds) {
  static const char* const kUnits[3] = {"d", "h", "min"};
  char text[32];
  formatSportsCountdown(seconds, kUnits, text, sizeof(text));
  return text;
}

static void testCountdown() {
  check("days and hours", countdown(2 * 86400 + 5 * 3600 + 600) == "2 d 5 h");
  check("hours and minutes", countdown(5 * 3600 + 12 * 60) == "5 h 12 min");
  check("minutes alone", countdown(12 * 60) == "12 min");
  check("a part of a minute counts as a whole one", countdown(1) == "1 min");
  check("59 minutes and a second are one hour", countdown(59 * 60 + 1) == "1 h 0 min");
  check("a start in the past says 0 minutes", countdown(-5) == "0 min");
  check("exactly one day", countdown(86400) == "1 d 0 h");
  // Far starts (never in a good file) stay readable numbers.
  check("a start 400 days away", countdown(400LL * 86400) == "400 d 0 h");
  check("a very far start is capped", countdown(int64_t(1) << 40) == "23148 d 3 h");
}

// A session may start less than 400 days before or after the time the
// file was made, not more (checked in 32 bits on the panel).
static void testSpan() {
  const uint32_t at = 1800000000u, span = 400u * 86400u;
  uint8_t kind = 0;
  uint32_t start = 0;
  auto session = [&](uint32_t when) {
    JsonDocument doc;
    JsonArray pair = doc.to<JsonArray>();
    pair.add("race");
    pair.add(when);
    return parseSportsSession(doc.as<JsonVariantConst>(), at, kind, start);
  };
  check("span: one second short of 400 days ahead", session(at + span - 1));
  check("span: 400 days ahead is refused", !session(at + span));
  check("span: one second short of 400 days back", session(at - span + 1));
  check("span: 400 days back is refused", !session(at - span));
  check("span: the largest time is refused", !session(0xFFFFFFFFu));
}

int main() {
  // A build that sets nothing asks the file every six hours.
  check("poll: every six hours by default", uspmini::kSportsPollMs == 6UL * 3600 * 1000);
  testGoodFiles();
  testBadFiles();
  testCollectorFile();
  testAge();
  testShownWeekend();
  testNextSession();
  testCountdown();
  testSpan();
  if (failed) {
    std::printf("%d checks FAILED\n", failed);
    return 1;
  }
  std::printf("all checks passed\n");
  return 0;
}
