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
constexpr int kStart = 21 * 60 + 23;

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
Result scan(const std::string& text, int start = kStart) {
  BallisticScan scan(start);
  size_t read = 0;
  while (read < text.size() && !scan.done()) assert(scan.feed(text[read++]));
  return {scan.found(), scan.done(), read};
}
bool found(const std::string& text, int start = kStart) { return scan(text, start).found; }

/** A short report with the given lines in the section of the threats. */
std::string report(const std::string& lines) {
  return "# SITREP\n\n## 3. CURRENT WARNING STATUS\n\n- m. Kyiv (м. Київ)\n\n"
         "## 4. THREAT ACTIVITY\n\n" + lines + "\n## 5. INCIDENT REPORTS\n\nNSTR.\n";
}

void testRealReports() {
  const std::string with = load("tests/samples/alerts_in_ua_kyiv_ballistic.md");
  const Result yes = scan(with);
  assert(yes.found && yes.done && yes.read < with.find("## 5. "));
  // For an alert that began 11 minutes after the line, or in the morning.
  assert(!found(with, 21 * 60 + 33) && !found(with, 9 * 60));

  const std::string without = load("tests/samples/alerts_in_ua_no_ballistic.md");
  const Result no = scan(without, 19 * 60 + 40);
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
  for (const char* line : {
           "",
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
  assert(!scan("<html>502 Bad gateway</html>").done);
}

void testTimes() {
  assert(minuteOfDay("00:00") == 0 && minuteOfDay("23:59") == 1439);
  for (const char* bad : {"24:00", "12:60", "1a:00", "12:0a", "12-00", ":::::"})
    assert(minuteOfDay(bad) == -1);
  assert(lineOfAlert(kStart - 10, kStart) && !lineOfAlert(kStart - 11, kStart));
  assert(lineOfAlert(kStart + 180, kStart));   // past midnight
  assert(lineOfAlert(23 * 60 + 55, 3) && !lineOfAlert(23 * 60 + 52, 3));
  assert(lineOfAlert(2, 23 * 60 + 58) && !lineOfAlert(23 * 60 + 40, 23 * 60 + 58));
}

void testWatch() {
  BallisticWatch watch;
  assert(!watch.due(0));                            // no alert
  watch.follow(true, nullptr);
  watch.follow(true, "soon");
  assert(!watch.due(0));                            // the time is not known
  watch.follow(true, "2026-12-28 21:23:47");
  watch.follow(true, "2026-12-28 21:40:00");        // the first time counts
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
  watch.follow(true, "2026-12-28 21:23:47");
  assert(watch.found());                               // until the alert ends
  watch.follow(false, "2026-12-28 22:10:00");
  assert(!watch.found() && watch.start() == -1 && !watch.due(now));
}
}  // namespace

int main() {
  testRealReports();
  testCutOff();
  testOtherForms();
  testTimes();
  testWatch();
  std::puts("PASS: ballistic missiles over Kyiv in the report of alerts.in.ua");
}
