// Tries which outage plan stays on the screen after an answer without a
// usable plan and after midnight (src/MiniPowerKeep.h, spanGroup() in
// src/MiniPowerSpan.h). Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_power_keep.cpp -o /tmp/test_power_keep
//   /tmp/test_power_keep
//
// The answers follow the shape of real ones. During emergency outages
// (dtek-kem, 2026-12-24) the source sent "class":"planned" with
// "plan_status":"emergency" and two empty days; an operator without a plan
// for the day (rivneoblenergo, the same night) had "plan_status":"waiting",
// two empty days and "stale":true.
#include <cstdio>
#include <string>
#include "MiniPowerSpan.h"
#include "MiniPowerDisplayBoundary.h"

using namespace uspmini;

namespace {

// Prints one check and gives 1 when it failed.
int check(const char* name, bool ok) {
  std::printf("%-62s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

constexpr int64_t kAt = 1797210633LL;   // 2026-12-14 03:10:33 in Kyiv
constexpr int64_t kNow = kAt + 5;       // when the panel reads the answer
constexpr int64_t kMidnight = 1797285600LL;   // 2026-12-15 00:00 in Kyiv
constexpr uint32_t kRev = 70496;

const char kToday[] =
    "{\"start\":\"2026-12-14T00:00:00+02:00\",\"end\":\"2026-12-14T04:00:00+02:00\",\"kind\":\"off\"}";
const char kOtherToday[] =
    "{\"start\":\"2026-12-14T08:00:00+02:00\",\"end\":\"2026-12-14T09:00:00+02:00\",\"kind\":\"off\"}";
const char kTomorrow[] =
    "{\"start\":\"2026-12-15T02:00:00+02:00\",\"end\":\"2026-12-15T06:00:00+02:00\",\"kind\":\"off\"}";

// What the source says in one answer.
struct Answer {
  const char* cls = "planned";
  const char* status = "applies";
  bool stale = false;
  const char* today = kToday;
  const char* tomorrow = kTomorrow;
  uint32_t rev = kRev;
};

std::string text(const Answer& a) {
  return std::string("{\"at\":\"2026-12-14T01:10:33Z\",\"group\":{\"key\":\"yasno:1.1\","
                     "\"operator_id\":\"yasno\",\"group\":\"1.1\",\"class\":\"") + a.cls +
         "\",\"today\":[" + a.today + "],\"tomorrow\":[" + a.tomorrow +
         "],\"plan_status\":\"" + a.status + "\"},\"operator\":{\"id\":\"yasno\","
         "\"updated_at\":\"" + (a.stale ? "2026-12-13T20:00:00Z" : "2026-12-14T01:05:59Z") +
         "\",\"stale\":" + (a.stale ? "true" : "false") + "},\"rev\":" + std::to_string(a.rev) + "}";
}

// Put an answer into `s`, which holds the answer before it.
bool read(const Answer& a, PowerSnapshot& s, bool* noPlan = nullptr) {
  const std::string body = text(a);
  const PowerSummary summary{kRev, kAt, true, 0};
  return spanGroup(body.data(), body.size(), "yasno", "1.1", kNow, summary, s, noPlan);
}

// A panel that has a good plan of today and tomorrow.
PowerSnapshot goodPlan() {
  PowerSnapshot s;
  read(Answer{}, s);
  return s;
}

PowerTitle title(const PowerSnapshot& s, int64_t now, bool online = true) {
  const auto state = powerView(s, now, online);
  const auto b = nextDisplayPowerBoundary(s, now, online);
  return powerTitle(&s, state, now, b);
}

// True when today's plan is drawn and its first outage starts at `minute`.
bool drawn(const PowerSnapshot& s, int64_t now, int minute) {
  return powerDayKept(s, false, now) && s.today.count == 1 && s.today.slots[0].start == minute;
}

int testOldAnswer() {
  Answer old;
  old.stale = true;
  PowerSnapshot s;   // the panel has just started: nothing came before
  int failed = check("old answer is read", read(old, s) && !s.fresh);
  failed += check("old answer after a start: today's plan is drawn", drawn(s, kNow, 0));
  failed += check("old answer: the title says the data is old", title(s, kNow) == PowerTitle::Stale);
  failed += check("old answer: no countdown", !nextDisplayPowerBoundary(s, kNow, true).valid);

  // `old` was updated at 22:00 in Kyiv the day before, the good plan at 03:05.
  s = goodPlan();
  old.today = kOtherToday;
  failed += check("old answer does not replace a newer plan",
                  read(old, s) && drawn(s, kNow, 0) && title(s, kNow) == PowerTitle::Stale);
  s = goodPlan();
  s.operatorAt = kAt - 12 * 3600;   // the plan before is older than `old`
  failed += check("old answer replaces a plan that is still older",
                  read(old, s) && drawn(s, kNow, 480));

  s = goodPlan();
  old.today = old.tomorrow = "";
  failed += check("old answer without a plan: the plan before stays",
                  read(old, s) && drawn(s, kNow, 0) && powerDayKept(s, true, kNow) &&
                      s.tomorrow.count == 1);
  old.cls = "unknown";
  failed += check("old answer of an unknown class: plan stays, marked old",
                  read(old, s) && drawn(s, kNow, 0) && title(s, kNow) == PowerTitle::Stale);
  return failed;
}

int testEmergency() {
  Answer emergency;
  emergency.cls = "emergency";
  PowerSnapshot s;
  int failed = check("emergency: the plan is drawn", read(emergency, s) && drawn(s, kNow, 0));
  failed += check("emergency: the title says so", title(s, kNow) == PowerTitle::Emergency);
  failed += check("emergency: no countdown of the plan", !nextDisplayPowerBoundary(s, kNow, true).valid);

  s = goodPlan();
  emergency.today = "";
  failed += check("emergency without a plan: the plan before stays",
                  read(emergency, s) && drawn(s, kNow, 0) && title(s, kNow) == PowerTitle::Emergency);
  // The source falls silent: old data, but the plan is still there.
  failed += check("an hour after an emergency answer: old, still drawn",
                  drawn(s, kNow + 3600, 0) && title(s, kNow + 3600) == PowerTitle::Stale);
  return failed;
}

// The two answers the source really sent (see the top of this file).
int testRealAnswers() {
  Answer emergency;
  emergency.status = "emergency";
  emergency.today = emergency.tomorrow = "";
  PowerSnapshot s;
  int failed = check("Kyiv, after a start: the title says emergency",
                     read(emergency, s) && s.emergency && title(s, kNow) == PowerTitle::Emergency);
  s = goodPlan();
  failed += check("Kyiv, with a plan before: emergency, the plan stays",
                  read(emergency, s) && drawn(s, kNow, 0) && title(s, kNow) == PowerTitle::Emergency);

  failed += check("Kyiv, the network is lost: emergency for 45 minutes, then old",
                  title(s, kNow + 60, false) == PowerTitle::Emergency &&
                      title(s, kNow + 2700, false) == PowerTitle::Stale);

  Answer waiting;
  waiting.status = "waiting";
  waiting.stale = true;
  waiting.today = waiting.tomorrow = "";
  PowerSnapshot empty;
  failed += check("Rivne, after a start: the plan is not published yet",
                  read(waiting, empty) && title(empty, kNow) == PowerTitle::Waiting);
  failed += check("an hour later without an answer: no data",
                  title(empty, kNow + 3600) == PowerTitle::NoData);
  s = goodPlan();
  failed += check("Rivne, with a plan before: it stays, marked old",
                  read(waiting, s) && drawn(s, kNow, 0) && title(s, kNow) == PowerTitle::Stale);
  s = goodPlan();
  failed += check("a new plan after it is in force again",
                  read(emergency, s) && read(Answer{}, s) && !s.emergency &&
                      powerView(s, kNow, true) == PowerViewState::Reported);
  return failed;
}

int testOtherAnswers() {
  Answer local;
  local.cls = "local";
  PowerSnapshot s;
  int failed = check("not confirmed plan: drawn, the title says unsure",
                     read(local, s) && drawn(s, kNow, 0) && title(s, kNow) == PowerTitle::Unsure);

  s = goodPlan();
  Answer mismatch;
  mismatch.rev = kRev + 5;   // five snapshots after the summary: not trusted
  mismatch.today = kOtherToday;
  failed += check("answer of another snapshot: the plan before stays",
                  read(mismatch, s) && !s.matchingSummary && drawn(s, kNow, 0));
  failed += check("answer of another snapshot: marked old", title(s, kNow) == PowerTitle::Stale);
  PowerSnapshot empty;
  failed += check("answer of another snapshot alone: nothing is drawn",
                  read(mismatch, empty) && !powerDayKept(empty, false, kNow) &&
                      title(empty, kNow) == PowerTitle::NoData);

  // The request names the group; an answer of another one is not read at all.
  s = goodPlan();
  const std::string other = text(Answer{});
  const PowerSummary summary{kRev, kAt, true, 0};
  failed += check("answer of another group: refused, the plan before stays",
                  !spanGroup(other.data(), other.size(), "yasno", "2.1", kNow, summary, s) &&
                      !spanGroup(other.data(), other.size(), "dtek-kem", "1.1", kNow, summary, s) &&
                      drawn(s, kNow, 0) && s.fresh);

  s = goodPlan();
  Answer cleared;
  cleared.today = "";
  failed += check("a current answer without outages is taken as it is",
                  read(cleared, s) && s.today.count == 0);

  s = goodPlan();
  failed += check("no network: old, still drawn",
                  drawn(s, kNow, 0) && title(s, kNow, false) == PowerTitle::Stale);
  // The time servers do not answer: MiniClient::powerState() gives Unknown.
  failed += check("clock not confirmed: old, no countdown title",
                  powerTitle(&s, PowerViewState::Unknown, kNow, PowerBoundary{}) ==
                      PowerTitle::Stale);
  return failed;
}

// The answer says that it has no plan for today, so the backup is asked.
bool saysNoPlan(const Answer& a, PowerSnapshot s = {}) {
  bool noPlan = !a.today[0];   // must be set in both cases
  return read(a, s, &noPlan) && noPlan;
}

// Vinnytsia, Ternopil and Ivano-Frankivsk, 2026-12-30: "applies", not old,
// and two empty days.
int testNoPlanToday() {
  Answer empty, old, emergency;
  empty.today = empty.tomorrow = old.today = emergency.today = "";
  old.stale = true;
  emergency.status = "emergency";
  int failed = check("a good answer without today's plan says so", saysNoPlan(empty));
  failed += check("not one with a plan, an old one or an emergency",
                  !saysNoPlan(Answer{}) && !saysNoPlan(old) && !saysNoPlan(emergency));
  PowerSnapshot s;
  failed += check("such an answer alone: plan incomplete, not power all day",
                  read(empty, s) && title(s, kNow) == PowerTitle::Incomplete);

  PowerSnapshot backup = goodPlan();
  backup.backup = true;
  s = backup;
  failed += check("it does not replace today's plan of the backup source",
                  read(empty, s) && s.backup && s.fresh && drawn(s, kNow, 0) && saysNoPlan(empty, s));
  failed += check("an emergency does, and the plan stays drawn",
                  read(emergency, s) && !s.backup && s.emergency && drawn(s, kNow, 0));
  s = backup;
  Answer other;
  other.today = kOtherToday;
  failed += check("a plan of the main source does", read(other, s) && !s.backup && drawn(s, kNow, 480));
  s = backup;
  s.snapshotAt = kNow - 2701;
  failed += check("it replaces a backup plan that is too old", read(empty, s) && !s.backup);
  s = backup;
  s.today.date = s.tomorrow.date = 20261201;
  failed += check("and one of another day", read(empty, s) && !s.backup);
  return failed;
}

int testMidnight() {
  PowerSnapshot s = goodPlan();
  int failed = check("before midnight nothing moves",
                     !startPowerDay(s, kMidnight - 1) && drawn(s, kMidnight - 1, 0));
  failed += check("at midnight tomorrow's plan becomes today's",
                  startPowerDay(s, kMidnight) && drawn(s, kMidnight, 120) && !s.tomorrow.count);
  failed += check("it is moved once", !startPowerDay(s, kMidnight + 60));
  failed += check("without a new answer it is marked old",
                  title(s, kMidnight) == PowerTitle::Stale);
  // An answer five minutes before midnight is within the 45 minutes: the
  // countdown to the outage at 02:00 goes on over midnight without a jump.
  s = goodPlan();
  s.snapshotAt = s.operatorAt = kMidnight - 300;
  failed += check("23:59: two hours and a minute to the outage of tomorrow",
                  nextDisplayPowerBoundary(s, kMidnight - 60, true).left == 121);
  failed += check("00:01: the countdown goes on",
                  startPowerDay(s, kMidnight) &&
                      powerView(s, kMidnight + 60, true) == PowerViewState::Reported &&
                      nextDisplayPowerBoundary(s, kMidnight + 60, true).left == 119);
  const int64_t limit = kMidnight - 300 + 2700;
  failed += check("the answer gets 45 minutes old: marked, no countdown",
                  powerView(s, limit, true) == PowerViewState::Reported &&
                      title(s, limit + 1) == PowerTitle::Stale && drawn(s, limit + 1, 120) &&
                      !nextDisplayPowerBoundary(s, limit + 1, true).valid);
  s = goodPlan();
  failed += check("two days later nothing is moved or drawn",
                  !startPowerDay(s, kMidnight + 86400) && !powerDayKept(s, false, kMidnight + 86400));
  PowerSnapshot empty;
  failed += check("no plan: nothing to move", !startPowerDay(empty, kMidnight));
  return failed;
}

}  // namespace

int main() {
  const int failed = testOldAnswer() + testEmergency() + testRealAnswers() +
                     testOtherAnswers() + testNoPlanToday() + testMidnight();
  std::printf("%s: %d failed\n", failed ? "FAILED" : "ALL PASSED", failed);
  return failed ? 1 : 0;
}
