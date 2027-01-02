// Tries the backup source of the outage schedule (src/MiniPowerBackup.h):
// reading the parts of a file, and how its plan takes the place of the one
// from the main source and gives it back. Build and run from the repository
// folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_power_backup.cpp -o /tmp/test_power_backup
//   /tmp/test_power_backup
//
// The files tests/samples/outage_backup_* are real ones (see the README
// there). The other files are put together here.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <sstream>
#include <string>
#include "MiniPowerBackup.h"
#include "MiniPowerDisplayBoundary.h"
#include "MiniPowerPoll.h"
#include "MiniPowerSpan.h"

using namespace uspmini;

namespace {

int failures = 0;

// Prints one check and counts it when it failed.
void check(const char* name, bool ok) {
  std::printf("%-66s %s\n", name, ok ? "PASS" : "FAIL");
  if (!ok) ++failures;
}

constexpr int64_t kToday = 1797976800LL;      // 2026-12-23 00:00 in Kyiv
constexpr int64_t kTomorrow = 1798063200LL;   // 2026-12-24 00:00 in Kyiv
constexpr int64_t kNow = kToday + 22 * 3600;

// 24 hours with the same value.
std::string hours(const char* value) {
  std::string out;
  for (int h = 1; h <= 24; ++h)
    out += (h > 1 ? ",\"" : "\"") + std::to_string(h) + "\":\"" + value + "\"";
  return out;
}

// `text` with the value of one hour changed.
std::string withHour(std::string text, int hour, const char* value) {
  const std::string name = "\"" + std::to_string(hour) + "\":\"";
  const size_t from = text.find(name) + name.size();
  return text.replace(from, text.find('"', from) - from, value);
}

// One day of a file: its midnight, one group and the 24 hours of it.
std::string day(int64_t midnight, const char* group, const std::string& values) {
  return "\"" + std::to_string(midnight) + "\":{\"GPV99.1\":{" + hours("maybe") + "},\"GPV" +
         group + "\":{" + values + "}}";
}

std::string file(const std::string& days) {
  return "{\"regionId\":\"sumy\",\"fact\":{\"data\":{" + days +
         "},\"update\":null,\"today\":1797976800},\"preset\":{\"data\":{\"GPV1.1\":{}}}}";
}

// Give `text` to a scan. False when the scan refused it.
template <class Scan> bool feed(Scan& scan, const std::string& text) {
  for (const char c : text) {
    if (scan.done()) return true;
    if (!scan.feed(c)) return false;
  }
  return true;
}

// A day as "off 120-600, on 600-720": easy to compare and to read.
std::string shown(const PowerDay& day) {
  static const char* const kNames[] = {"?", "on", "off", "maybe"};
  std::string out;
  for (unsigned i = 0; i < day.count; ++i) {
    const auto& slot = day.slots[i];
    out += (i ? ", " : "") + std::string(kNames[unsigned(slot.kind)]) + " " +
           std::to_string(slot.start) + "-" + std::to_string(slot.end);
  }
  return out;
}

std::string readSample(const std::string& name = "kyiv.json") {
  std::ifstream in("tests/samples/outage_backup_" + name, std::ios::binary);
  std::stringstream text;
  text << in.rdbuf();
  return text.str();
}

PowerTitle title(const PowerSnapshot& s, int64_t now) {
  const auto state = powerView(s, now, true);
  const auto next = state == PowerViewState::Reported ? nextDisplayPowerBoundary(s, now, true)
                                                      : PowerBoundary{};
  return powerTitle(&s, state, now, next);
}

void testOperators() {
  char region[kBackupRegionSize];
  check("Kyiv has a file", backupRegion("dtek-kem", region) && !strcmp(region, "kyiv"));
  check("the longest name fits", backupRegion("prykarpattiaoblenergo", region) &&
                                     !strcmp(region, "ivano-frankivsk"));
  check("the other operator of Dnipro has no file",
        !backupRegion("cek-dnipro", region) && !region[0]);
  check("Chernivtsi has a file, Chernihiv keeps its own",
        backupRegion("chernivtsioblenergo", region) && !strcmp(region, "chernivtsi") &&
            backupRegion("chernihivoblenergo", region) && !strcmp(region, "chernihiv"));
  check("the beginning of a name is not enough", !backupRegion("dtek-ke", region));
  check("nor is a longer name", !backupRegion("dtek-kemm", region));
  check("no operator", !backupRegion("", region));
}

void testRealFile() {
  const std::string text = readSample();
  BackupPlanScan plan("10.1", kNow);
  check("real file: read to the end of the plans", feed(plan, text) && plan.done());
  check("real file: today of 10.1", shown(plan.today()) ==
        "off 0-30, on 30-60, off 60-120, on 120-330, off 330-780, on 780-870, off 870-1440");
  check("real file: tomorrow of 10.1", shown(plan.tomorrow()) ==
        "on 0-120, off 120-600, on 600-690, off 690-1260, on 1260-1380, off 1380-1440");
  check("real file: both days can be drawn",
        reportOnlyDay(plan.today(), kyivDay(kNow)) &&
        reportOnlyDay(plan.tomorrow(), nextDay(kyivDay(kNow))));
  BackupNoteScan note;
  feed(note, text.substr(text.size() - 900));
  check("real file: updated, emergency outages", note.good() && note.emergency());
  BackupPlanScan late("10.1", kNow + 3 * 86400);
  check("real file, three days later: no plan at all",
        feed(late, text) && late.done() && !late.today().count && !late.tomorrow().count);
}

// In Chernivtsi a group has one number: "1" is not the beginning of "10".
void testGroupsWithOneNumber() {
  const std::string text = readSample("chernivtsi.json");
  constexpr int64_t kNoon = 1798408800LL + 12 * 3600;   // 2026-12-28 in Kyiv
  const auto today = [&](const char* group) {
    BackupPlanScan plan(group, kNoon);
    return feed(plan, text) ? shown(plan.today()) : "refused";
  };
  check("Chernivtsi: today of 1", today("1") ==
        "on 0-480, off 480-600, maybe 600-630, on 630-960, off 960-1080, maybe 1080-1110, "
        "on 1110-1440");
  check("Chernivtsi: today of 10 and 12", today("10") == "on 0-1440" &&
        today("12") == "on 0-600, off 600-720, maybe 720-750, on 750-1440");
  check("Chernivtsi: there is no group 1.1", today("1.1").empty());
  const auto chernivtsi = [](const char* group) {
    return validPowerChoice("chernivtsioblenergo", group);
  };
  check("Chernivtsi has the groups 1 to 12", chernivtsi("1") && chernivtsi("9") &&
        chernivtsi("10") && chernivtsi("12"));
  check("Chernivtsi: no other groups", !chernivtsi("0") && !chernivtsi("13") && !chernivtsi("20") &&
        !chernivtsi("01") && !chernivtsi("112") && !chernivtsi("1.1") && !chernivtsi(""));
  check("other operators have two numbers",
        validPowerChoice("dtek-kem", "1.1") && validPowerChoice("dtek-kem", "60.1") &&
            !validPowerChoice("dtek-kem", "1") && !validPowerChoice("chernihivoblenergo", "12") &&
            !validPowerChoice("../etc", "1.1"));
  check("safe in an address: one or two numbers", safeId("1", true) && safeId("12", true) && safeId("60.1", true));
  check("safe in an address: nothing else", !safeId("", true) && !safeId("1.", true) &&
        !safeId(".1", true) && !safeId("1.1.1", true) && !safeId("1a", true) && !safeId("1/2", true));
}

// Rivne, 2026-12-31: the operator has published nothing for today.
void testAwaited() {
  constexpr int64_t kDay = 1798668000LL;   // 2026-12-31 00:00 in Kyiv
  constexpr int64_t kEvening = kDay + 20 * 3600;
  const std::string text = readSample("rivne.json");
  const auto awaited = [](const std::string& file, int64_t now) {
    BackupPlanScan plan("1.1", now);
    return feed(plan, file) && plan.awaited();
  };
  check("Rivne: the schedule is awaited", awaited(text, kEvening));
  check("Rivne: not known on the next day, the file is of the day before",
        !awaited(text, kEvening + 86400));
  check("Kyiv: a file with today's plan is not awaited", !awaited(readSample(), kNow));
  check("a group that the file does not have is not awaited",
        !awaited(file(day(kToday, "10.1", hours("no"))), kNow));
  check("a file cut before the day it was read for", !awaited(text.substr(0, 90), kEvening));
  check("tomorrow alone: today is awaited", awaited(file(day(kTomorrow, "1.1", hours("no"))), kNow));

  BackupPlanScan plan("1.1", kEvening);
  feed(plan, text);
  PowerSnapshot s;
  noteBackupAwaited(plan, kEvening, s);
  check("awaited: the title says so for 45 minutes",
        title(s, kEvening) == PowerTitle::Waiting && powerAwaited(s, kEvening + 2700) &&
            title(s, kEvening + 2701) == PowerTitle::NoData);
  s = {};
  s.today.date = 20261231;
  s.today.slots[s.today.count++] = {0, 60, PowerSlot::Off};
  noteBackupAwaited(plan, kEvening, s);
  check("awaited: a plan known for today stays", s.today.count == 1 && !s.waiting);
  s = {};
  s.fresh = s.matchingSummary = s.emergency = true;
  noteBackupAwaited(plan, kEvening, s);
  check("awaited: a good answer of the main source stays", s.emergency && !s.waiting);
  s = {};
  s.tomorrow.date = 20270101;
  s.tomorrow.slots[s.tomorrow.count++] = {0, 60, PowerSlot::Off};
  noteBackupAwaited(plan, kEvening, s);
  check("awaited: a plan known for tomorrow stays", s.waiting && s.tomorrow.count == 1);
}

// "Awaited" at 23:59 is about that day only.
void testAwaitedAtMidnight() {
  constexpr int64_t kMidnight = 1798754400LL;   // 2027-01-01 00:00 in Kyiv
  BackupPlanScan plan("1.1", kMidnight - 60);
  feed(plan, readSample("rivne.json"));
  PowerSnapshot s;
  noteBackupAwaited(plan, kMidnight - 60, s);
  check("23:59, awaited: said until midnight",
        powerAwaited(s, kMidnight - 1) && title(s, kMidnight - 1) == PowerTitle::Waiting);
  check("after midnight: nothing is known about the new day",
        !powerAwaited(s, kMidnight) && title(s, kMidnight) == PowerTitle::NoData);

  s = {};
  s.tomorrow.date = 20270101;
  s.tomorrow.slots[s.tomorrow.count++] = {120, 240, PowerSlot::Off};
  noteBackupAwaited(plan, kMidnight - 60, s);
  check("23:59, awaited, with a plan for tomorrow", title(s, kMidnight - 1) == PowerTitle::Waiting);
  check("after midnight that plan is drawn, and nothing is awaited",
        startPowerDay(s, kMidnight) && shown(s.today) == "off 120-240" &&
            !powerAwaited(s, kMidnight) && title(s, kMidnight) != PowerTitle::Waiting);
}

/** The change time that the scan finds in a file that begins with `begin`. */
uint32_t changedAt(const std::string& begin) {
  BackupPlanScan plan("10.1", kNow);
  feed(plan, begin + "\"fact\":{\"data\":{" + day(kToday, "10.1", hours("no")) + "}}}");
  return plan.today().count ? plan.changedAt() : 1;   // 1: the plan was lost
}

void testChangeTime() {
  const uint32_t at = 1798206073;   // 2026-12-25 15:41:13 in Kyiv
  check("change time, as the source writes it",
        changedAt("{\n  \"lastUpdated\": \"2026-12-25T13:41:13.231Z\",\n  ") == at);
  check("change time without spaces and with an offset",
        changedAt("{\"lastUpdated\":\"2026-12-25T15:41:13+02:00\",") == at);
  check("no change time: the plan is still read", changedAt("{") == 0);
  for (const char* bad : {"null", "5", "\"\"", "\"yesterday\"", "\"2026-13-25T13:41:13Z\"",
                          "\"2026-12-25T13:41:13.231Z and a long text after it\""})
    check(bad, changedAt(std::string("{\"lastUpdated\":") + bad + ",") == 0);

  PowerSnapshot s;
  s.backup = true;
  s.changedAt = at;
  char text[6];
  check("changed today: the time in Kyiv",
        powerChangedText(s, at + 3600, text) && !strcmp(text, "15:41"));
  check("the last minute of the day", powerChangedText(s, at + 8 * 3600, text) &&
                                          !strcmp(text, "15:41"));
  check("changed on another day: the date",
        powerChangedText(s, at + 9 * 3600, text) && !strcmp(text, "25.12"));
  s.backup = false;
  check("a plan of the main source has no such text", !powerChangedText(s, at, text));
  s.backup = true;
  s.changedAt = 0;
  check("nor has a plan with an unknown time", !powerChangedText(s, at, text));
}

// The third part of a file starts anywhere, also inside a text.
void testPartOfFile() {
  const std::string text = readSample();
  const size_t name = text.find("\"1798063200\":");
  bool good = name != std::string::npos;
  for (size_t back = 0; good && back < 60; ++back) {
    BackupPlanScan plan("9.1", kNow);
    good = feed(plan, text.substr(name - back)) && plan.done() && !plan.today().count &&
           plan.tomorrow().count;
  }
  check("tomorrow is found from any beginning before its name", good);
  BackupPlanScan cut("9.1", kNow);
  check("a file cut inside tomorrow: today is there, more is to come",
        feed(cut, text.substr(0, name + 200)) && cut.today().count && !cut.done());
}

void testHours() {
  std::string values = hours("yes");
  const char* const kinds[] = {"no", "first", "second", "maybe", "mfirst", "msecond"};
  for (int i = 0; i < 6; ++i) values = withHour(values, 2 + 4 * i, kinds[i]);
  BackupPlanScan plan("1.1", kNow);
  check("every value of an hour is read", feed(plan, file(day(kToday, "1.1", values))));
  // 13 intervals do not fit: only those without power are kept.
  check("too many intervals: hours with power are left out", shown(plan.today()) ==
        "off 60-120, off 300-330, off 570-600, maybe 780-840, maybe 1020-1050, maybe 1290-1320");

  BackupPlanScan on("1.1", kNow);
  feed(on, file(day(kToday, "1.1", hours("yes"))));
  check("a day without outages is known, not empty", shown(on.today()) == "on 0-1440");

  std::string striped;
  for (int h = 1; h <= 24; ++h)
    striped += (h > 1 ? ",\"" : "\"") + std::to_string(h) + "\":\"" + (h % 2 ? "no" : "yes") + "\"";
  BackupPlanScan many("1.1", kNow);
  check("more than 8 outages are refused, not cut",
        !feed(many, file(day(kToday, "1.1", striped))) && !many.today().count);
}

void testBadFiles() {
  const auto refused = [](const std::string& text) {
    BackupPlanScan plan("1.1", kNow);
    return !feed(plan, text) && !plan.today().count;
  };
  const std::string good = hours("yes");
  check("an unknown value is refused", refused(file(day(kToday, "1.1", withHour(good, 5, "off")))));
  check("a missing hour is refused",
        refused(file(day(kToday, "1.1", good.substr(0, good.rfind(','))))));
  check("an hour 25 is refused", refused(file(day(kToday, "1.1", good + ",\"25\":\"no\""))));
  check("a deeper object is refused", refused("\"1797976800\":{\"GPV1.1\":{\"1\":{\"1\":{"));

  BackupPlanScan other("1.1", kNow);
  check("a file without the group: no plan",
        feed(other, file(day(kToday, "1.10", good) + "," + day(kTomorrow, "11.1", good))) &&
        other.done() && !other.today().count && !other.tomorrow().count);
  BackupPlanScan page("1.1", kNow);
  check("an error page: no plan and no end",
        feed(page, "<html>404: Not Found</html>") && !page.done() && !page.today().count);
}

void testDates() {
  const std::string good = hours("yes");
  BackupPlanScan old("1.1", kNow);
  feed(old, file(day(kToday - 86400, "1.1", good)));
  check("the plan of yesterday is not used", !old.today().count && !old.tomorrow().count);

  BackupPlanScan second("1.1", kNow);
  feed(second, file(day(kToday - 86400, "1.1", good) + "," + day(kToday, "1.1", good)));
  check("today may be the second day of the file", second.today().count == 1);

  // 28 March 2027 has 23 hours. The next midnight is in summer time.
  const int64_t change = 1806184800LL, after = 1806267600LL;
  BackupPlanScan spring("1.1", change + 7200);
  feed(spring, file(day(change, "1.1", good) + "," + day(after, "1.1", good)));
  check("the day when the clocks change stays unknown", !spring.today().count);
  check("the day after it is found by its summer midnight", spring.tomorrow().count == 1);
  check("midnight in winter, summer and on both days of change",
        kyivMidnight({2026, 12, 24}) == kTomorrow && kyivMidnight({2027, 3, 28}) == change &&
        kyivMidnight({2027, 3, 29}) == after && kyivMidnight({2026, 10, 25}) == 1792875600LL &&
        kyivMidnight({2026, 10, 26}) == 1792965600LL);
}

// The end of a file with the operator's message and the update result.
std::string note(const char* message, const char* ok) {
  return std::string("\"yes\"}},\"updateFact\":\"x\"},\n  \"attention\": ") + message +
         ",\n  \"lastUpdateStatus\": {\n    \"status\": \"x\",\n    \"ok\": " + ok +
         ",\n    \"code\": 200\n  },\n  \"meta\": {}\n}";
}

void testNote() {
  const auto scan = [](const std::string& text) {
    BackupNoteScan note;
    feed(note, text);
    return note;
  };
  check("no message, updated", scan(note("null", "true")).good() &&
                               !scan(note("null", "true")).emergency());
  check("the last update failed", !scan(note("null", "false")).good());
  check("a message about something else",
        !scan(note("{\"text\": \"Технічні роботи, \\\"attention\\\": к\"}", "true")).emergency());
  check("a message that begins with a capital letter",
        scan(note("{\"text\": \"Екстрені відключення\"}", "true")).emergency());
  const auto says = [&](const std::string& message) {
    return scan(note(("{\"text\": \"" + message + "\"}").c_str(), "true")).emergency();
  };
  BackupNoteScan poltava;
  feed(poltava, readSample("poltava_end.txt"));
  check("real end of the Poltava file: a schedule of emergency outages",
        poltava.good() && poltava.emergency());
  check("Poltava without that schedule: the usual plan",
        !says("У зв'язку зі складною ситуацією в енергосистемі України, в Полтавській області "
              "застосовується ГПВ в обсязі 1 черга."));
  check("Dnipro: the plan may be not in force",
        says("Повідомлено про аварію або масові відключення. Графік може не діяти."));
  check("a usual repair or a usual plan is not an emergency",
        !says("Аварійні роботи на підстанції. Планові та аварійні ремонти.") &&
            !says("Плановий графік із резервного джерела."));
  check("emergency words after the message do not count",
        !scan(note("null", "true") + "екстрені").emergency());
  check("a cut file has no result", !scan("\"attention\": null, \"lastUpdate").good());
}

// The answer of the main source for a group with one outage today.
std::string mainAnswer(const char* status, bool stale) {
  return std::string("{\"at\":\"2026-12-23T20:00:00Z\",\"group\":{\"key\":\"dtek-kem:10.1\","
                     "\"operator_id\":\"dtek-kem\",\"group\":\"10.1\",\"class\":\"planned\","
                     "\"today\":[") +
         (strcmp(status, "applies") ? "" : "{\"start\":\"2026-12-23T01:00:00+02:00\","
          "\"end\":\"2026-12-23T02:00:00+02:00\",\"kind\":\"off\"}") +
         "],\"tomorrow\":[],\"plan_status\":\"" + status + "\"},\"operator\":{\"id\":"
         "\"dtek-kem\",\"updated_at\":\"2026-12-23T19:59:00Z\",\"stale\":" +
         (stale ? "true" : "false") + "},\"rev\":5}";
}

bool readMain(const char* status, bool stale, PowerSnapshot& s) {
  const std::string text = mainAnswer(status, stale);
  const PowerSummary summary{5, kNow, true, 0};
  return spanGroup(text.data(), text.size(), "dtek-kem", "10.1", kNow, summary, s);
}

void testUse() {
  BackupPlanScan plan("10.1", kNow);
  feed(plan, readSample());
  PowerSnapshot s;
  useBackupPlan(plan, false, kNow, s);
  check("backup plan: knows when its file changed",
        s.changedAt == kNow + 82);   // 20:01:22 UTC in the sample
  check("backup plan: in force, with a countdown",
        powerView(s, kNow, true) == PowerViewState::Reported && title(s, kNow) != PowerTitle::Stale &&
        s.backup);
  check("backup plan: old after 45 minutes", title(s, kNow + 2701) == PowerTitle::Stale);

  readMain("applies", true, s);
  check("an old answer of the main source does not replace it",
        s.backup && s.today.count == plan.today().count &&
        powerView(s, kNow, true) == PowerViewState::Reported);
  readMain("emergency", false, s);
  check("a good answer does: emergency, the known plan stays drawn",
        !s.backup && !s.changedAt && s.emergency && shown(s.today) == shown(plan.today()));
  readMain("applies", false, s);
  check("back to the plan of the main source", !s.backup && shown(s.today) == "off 60-120");

  useBackupPlan(plan, true, kNow, s);
  check("backup plan with emergency outages: drawn, no countdown",
        title(s, kNow) == PowerTitle::Emergency && powerDayKept(s, false, kNow));

  const std::string today = file(day(kToday, "10.1", hours("no")));
  BackupPlanScan only("10.1", kNow);
  feed(only, today);
  useBackupPlan(only, false, kNow, s);
  check("a file without tomorrow keeps the plan known for it",
        shown(s.today) == "off 0-1440" && shown(s.tomorrow) == shown(plan.tomorrow()));
  check("and it becomes today's at midnight",
        startPowerDay(s, kTomorrow) && s.backup && shown(s.today) == shown(plan.tomorrow()));
}

}  // namespace

int main() {
  testOperators();
  testRealFile();
  testGroupsWithOneNumber();
  testAwaited();
  testAwaitedAtMidnight();
  testChangeTime();
  testPartOfFile();
  testHours();
  testBadFiles();
  testDates();
  testNote();
  testUse();
  if (failures) {
    std::printf("%d checks failed\n", failures);
    return 1;
  }
  std::puts("PASS: backup source of the outage schedule");
}
