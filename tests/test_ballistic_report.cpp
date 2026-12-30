// The search for ballistic missiles over Kyiv in the report of alerts.in.ua
// (src/MiniBallisticReport.h).
//
// tests/samples has two real reports of 28 December 2026: one with ballistic
// missiles over Kyiv (alert at 21:23), one where only an unofficial message
// without a place speaks of them (alert at 19:40). The other cases are
// changed copies of the first one.
// Run from the repository folder:
//   g++ -std=c++17 -I src tests/test_ballistic_report.cpp -o /tmp/t && /tmp/t
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include "MiniBallisticReport.h"

using namespace uspmini;

namespace {
const std::string kLine = "- **21:22 — ballistic missiles** over m. Kyiv (м. Київ), ";

/** Minutes since 1970 of a time written as Kyiv Digital does. */
int32_t at(const char* time) {
  const int32_t minutes = localMinutes(time, ' ');
  assert(minutes > 0);
  return minutes;
}
const int32_t kStart = at("2026-12-28 21:23:47");

std::string load(const char* path) {
  std::ifstream file(path);
  std::stringstream text;
  text << file.rdbuf();
  assert(!text.str().empty());
  return text.str();
}

struct Result {
  bool found, done;
  size_t read;   // bytes taken before the answer was known
};
Result scan(const std::string& text, int32_t start = kStart) {
  BallisticScan scan(start);
  size_t read = 0;
  while (read < text.size() && !scan.done()) assert(scan.feed(text[read++]));
  return {scan.found(), scan.done(), read};
}
bool found(const std::string& text, int32_t start = kStart) { return scan(text, start).found; }

/** A short report with the given lines in the section of the threats. */
std::string report(const std::string& lines, const std::string& time = "2026-12-28T21:34") {
  return "# SITREP\n\nLOCAL TIME     Monday (Europe/Kyiv, " + time + ":10+02:00)\n\n"
         "## 3. CURRENT WARNING STATUS\n\n- m. Kyiv (м. Київ)\n\n"
         "## 4. THREAT ACTIVITY\n\n" + lines + "\n## 5. INCIDENT REPORTS\n\nNSTR.\n";
}

void testRealReports() {
  const std::string with = load("tests/samples/alerts_in_ua_kyiv_ballistic.md");
  const Result yes = scan(with);
  assert(yes.found && yes.done && yes.read < with.find("## 5. "));
  // For an alert that began 11 minutes after the line, or a day later.
  assert(!found(with, at("2026-12-28 21:33:00")) && !found(with, at("2026-12-29 21:23:00")));

  const std::string without = load("tests/samples/alerts_in_ua_no_ballistic.md");
  const Result no = scan(without, at("2026-12-28 19:40:00"));
  assert(!no.found && no.done);
  assert(no.read <= without.find("## 5. ") + 40);   // the rest stays unread
}

// Cut off anywhere before the line: nothing is found, and the report does
// not count as read to the end.
void testCutOff() {
  const std::string with = load("tests/samples/alerts_in_ua_kyiv_ballistic.md");
  const size_t known = scan(with).read;
  for (size_t size = 0; size < known; size += 97) {
    const Result cut = scan(with.substr(0, size));
    assert(!cut.found && !cut.done);
  }
}

void testOtherForms() {
  assert(found(report(kLine + "Boryspilskyi raion (Бориспільський район) — text\n")));
  assert(found(report("- **21:30 — attack drones** over Kovel (Ковель) — text\n" + kLine + "\n")));
  assert(found(report("- **21:22 — ballistic missiles in flight (2 tracked)** over "
                      "Sumska oblast (Сумська область), m. Kyiv (м. Київ) — text\n")));
  assert(found(report("- **21:22 — ballistic missiles (1 tracked)** over m. Kyiv (м. Київ) — text\n")));
  assert(found(report("- **21:22 — ballistic missiles** over Sumskyi raion (Сумський район) and "
                      "m. Kyiv (м. Київ) — text\n")));
  for (const char* line : {
           "",
           // Sentences that only look like the start of such a line.
           "- **21:22 — ballistic missiles are not reported in m. Kyiv (example)\n",
           "- **21:22 — ballistic missiles are not reported** over m. Kyiv (м. Київ) — text\n",
           "- **21:22 — ballistic missiles** not over m. Kyiv (м. Київ) — text\n",
           "- **21:22 — ballistic missiles (many tracked)** over m. Kyiv (м. Київ) — text\n",
           "- **21:22 — ballistic missiles in flight over m. Kyiv (м. Київ), m. Sumy (м. Суми)\n",
           "- **21:22 — ballistic missiles** over m. Kyiv (example) — text\n",
           "- **21:22 — ballistic missiles** over m. Kyiv (м. Київ) is quiet — text\n",
           "- **21:22 — ballistic missiles** over near m. Kyiv (м. Київ) — text\n",
           "- **21:22 — ballistic missiles** over a place with a very long name that does not end "
           "before m. Kyiv (м. Київ) — text\n",
           "- **21:22 o'clock — ballistic missiles** over m. Kyiv (м. Київ) — text\n",
           "- **21:22 — ballistic missiles** over m. Sumy (м. Суми) — text\n",
           "- **21:22 — ballistic missiles** over Kyivska oblast (Київська область) — text\n",
           "- **21:22 — ballistic missiles** over m. Sumy (м. Суми) — towards m. Kyiv (м. Київ)\n",
           "- **21:22 — attack drones** over m. Kyiv (м. Київ) — ballistic missiles\n",
           "- **2x:22 — ballistic missiles** over m. Kyiv (м. Київ) — text\n",
           "- **25:22 — ballistic missiles** over m. Kyiv (м. Київ) — text\n",
           "* **21:22 — ballistic missiles** over m. Kyiv (м. Київ) — text\n"}) {
    const Result result = scan(report(line));
    assert(!result.found && result.done);
  }
  // The line outside of its section, or a section with another name.
  const std::string good = report(kLine);
  assert(found(good));
  std::string renamed = good;
  renamed.replace(renamed.find("THREAT"), 6, "TARGET");
  assert(!scan(renamed).found && !scan(renamed).done);
  assert(!found(report("") + kLine + "\n") && !found(kLine + "\n" + report("")));
  // Without the time of the report its lines cannot be placed in time.
  std::string undated = good;
  undated.replace(undated.find("2026-12-28T"), 11, "28 December");
  assert(!scan(undated).found && !scan(undated).done);
  assert(!scan("<html>502 Bad gateway</html>").done);
}

/** Is a ballistic line with this time taken for an alert since `start`? */
bool counts(const std::string& line, const std::string& reportTime, const char* start) {
  const Result result = scan(report("- **" + line + " — ballistic missiles** over m. Kyiv (м. Київ) — "
                                    "text\n", reportTime), at(start));
  assert(result.done);
  return result.found;
}

void testTimes() {
  for (const char* bad : {"", "soon", "2026-12-28", "2026-12-28 24:00", "2026-12-28 12:60",
                          "2026-02-30 12:00", "2026-12-28T12:00", "2026-12-28 1a:00"})
    assert(localMinutes(bad, ' ') == -1);
  const auto line = [](const char* text, const char* now) { return lineMinutes(text, at(now)); };
  assert(line("Dec 31, 23:58", "2027-01-01 00:05") == at("2026-12-31 23:58"));
  assert(line("Jan 1, 00:01", "2027-01-02 00:05") == at("2027-01-01 00:01"));
  for (const char* bad : {"24:00", "12:60", "1a:00", "12-00", "12:00 ", "Dec 00, 12:00",
                          "Dec 32, 12:00", "Dec 27 12:00", "Foo 27, 12:00", "Dec"})
    assert(line(bad, "2026-12-28 21:34:00") == -1);

  assert(counts("21:13", "2026-12-28T21:34", "2026-12-28 21:23:47"));    // 10 minutes before
  assert(!counts("21:12", "2026-12-28T21:34", "2026-12-28 21:23:47"));
  // Around midnight: a line of the day before has a date.
  assert(counts("Dec 28, 23:55", "2026-12-29T00:10", "2026-12-29 00:03:00"));
  assert(!counts("Dec 28, 23:52", "2026-12-29T00:10", "2026-12-29 00:03:00"));
  assert(counts("00:02", "2026-12-29T00:10", "2026-12-28 23:58:00"));
  assert(!counts("23:40", "2026-12-28T23:59", "2026-12-28 23:58:00"));
  // The same without a date, when the report is only just of the new day.
  assert(counts("23:59", "2026-12-29T00:00", "2026-12-28 23:58:00"));
  assert(!counts("23:40", "2026-12-29T00:00", "2026-12-28 23:58:00"));
  // An alert of more than 12 hours, and of more than a day.
  assert(counts("12:30", "2026-12-28T12:35", "2026-12-27 23:00:00"));
  assert(counts("23:30", "2026-12-28T23:35", "2026-12-27 21:00:00"));
  // The same time of the day, a day before the alert.
  assert(!counts("Dec 27, 21:22", "2026-12-28T21:34", "2026-12-28 21:23:47"));
  assert(!counts("21:22", "2026-12-27T21:34", "2026-12-28 21:23:47"));   // an old report
}

void testWatch() {
  BallisticWatch watch;
  assert(!watch.due(0));                            // no alert
  watch.follow(true, nullptr, 3137);
  watch.follow(true, "soon", 3137);
  assert(!watch.due(0));                            // the time is not known
  watch.follow(true, "2026-12-28 21:23:47", 3137);
  watch.follow(true, "2026-12-28 21:40:00", 3137);        // the first time counts
  assert(watch.start() == kStart && watch.due(0));

  uint32_t now = UINT32_MAX - 5000;                 // millis() starts again
  const auto pauseIs = [&](uint32_t ms) {
    return !watch.due(now + ms - 1) && watch.due(now + ms);
  };
  strcpy(watch.mark(), "Mon, 28 Dec 2026 19:39:04 GMT");
  watch.finish(false, 304, "", now);
  assert(pauseIs(30000) && watch.mark()[0] && !watch.found());
  watch.finish(false, 200, "report incomplete", now);
  assert(pauseIs(60000) && !watch.mark()[0]);
  watch.finish(false, 429, "rate limited", now);
  assert(pauseIs(120000));

  watch.finish(true, 200, "", now);
  assert(watch.found() && !watch.due(now + 600000));   // not asked any more
  watch.follow(true, "2026-12-28 21:23:47", 3137);
  assert(watch.found());                               // until the alert ends
  watch.follow(false, "2026-12-28 22:10:00", 3137);
  assert(!watch.found() && watch.start() == -1 && !watch.due(now));
}

// The answers of Kyiv Digital stop for hours and come back during an alert.
void testMissedAllClear() {
  for (const int32_t number : {3138, 3137, -1}) {
    BallisticWatch watch;
    watch.follow(true, "2026-12-28 21:23:47", 3137);
    watch.finish(true, 200, "", 0);
    watch.follow(true, "2026-12-29 09:30:00", number);
    const bool another = number == 3138;   // else the same alert, or not known
    assert(watch.found() == !another && watch.due(1000) == another);
    assert(watch.start() == (another ? at("2026-12-29 09:30:00") : kStart));
    assert(!another || !watch.mark()[0]);
  }
  // The number may come later than the alert.
  BallisticWatch watch;
  watch.follow(true, "2026-12-28 21:23:47", -1);
  watch.finish(true, 200, "", 0);
  watch.follow(true, "2026-12-28 21:23:47", 3137);
  assert(watch.found());
  watch.follow(true, "2026-12-29 09:30:00", 3138);
  assert(!watch.found());
}

/** A new alert does not shorten the pause after a refusal (403 or 429). */
void testRefusedPauseStays() {
  for (const int status : {403, 429})
    for (const bool missed : {false, true})   // was the all-clear seen?
      for (const uint32_t refusedAt : {1000u, UINT32_MAX - 5000}) {
        BallisticWatch watch;
        watch.follow(true, "2026-12-28 21:23:47", 3137);
        strcpy(watch.mark(), "Mon, 28 Dec 2026 19:39:04 GMT");
        watch.finish(true, status, "refused", refusedAt);
        if (!missed) watch.follow(false, "2026-12-28 22:02:00", 3137);
        watch.follow(true, "2026-12-28 23:55:14", 3138);
        assert(!watch.found() && !watch.mark()[0]);
        assert(watch.start() == at("2026-12-28 23:55:14"));
        assert(!watch.due(refusedAt + 30000) && !watch.due(refusedAt + 119999));
        assert(watch.due(refusedAt + 120000));
      }
  // After a good report, or a failure of another kind, a new alert asks at once.
  for (const char* error : {"", "HTTP transport"}) {
    BallisticWatch watch;
    watch.follow(true, "2026-12-28 21:23:47", 3137);
    watch.finish(false, *error ? -1 : 200, error, 1000);
    watch.follow(true, "2026-12-28 23:55:14", 3138);
    assert(watch.due(1001));
  }
}
}  // namespace

int main() {
  testRealReports();
  testCutOff();
  testOtherForms();
  testTimes();
  testWatch();
  testMissedAllClear();
  testRefusedPauseStays();
  std::puts("PASS: ballistic missiles over Kyiv in the report of alerts.in.ua");
}
