// Tries the top line of the power card (powerTitle in
// src/MiniPowerDisplayBoundary.h) on a computer. Build and run from the
// repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_power_title.cpp -o /tmp/test_power_title
//   /tmp/test_power_title
//
// Checks that "no outages" and "no more today" are said only when the
// plan has no gap from now on, and "plan incomplete" otherwise. Also checks
// that a countdown across a gap, or to the end of the known plan, is
// marked (CountdownGap, CountdownPlanEnd).
#include <cstdio>
#include <initializer_list>
#include "MiniPowerDisplayBoundary.h"

using namespace uspmini;

// Prints one check and gives 1 when it failed.
static int check(const char* name, bool ok) {
  std::printf("%-44s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

// 2026-12-11 10:00 UTC = 12:00 in Kyiv (UTC+2, no summer time).
constexpr int64_t kNow = 1797069600LL;

// A day of the plan for the given date with the given intervals.
static PowerDay day(Civil date, std::initializer_list<PowerInterval> slots) {
  PowerDay d;
  d.date = dateId(date);
  for (const auto& s : slots) d.slots[d.count++] = s;
  return d;
}

// A fresh plan received now, with today's and tomorrow's intervals.
static PowerSnapshot plan(std::initializer_list<PowerInterval> today,
                          std::initializer_list<PowerInterval> tomorrow) {
  PowerSnapshot s;
  s.today = day(kyivDay(kNow), today);
  s.tomorrow = tomorrow.size() ? day(nextDay(kyivDay(kNow)), tomorrow) : PowerDay{};
  s.snapshotAt = s.operatorAt = kNow;
  s.fresh = s.matchingSummary = s.reportedPlan = true;
  return s;
}

// The title for a plan, as the power card picks it.
static PowerTitle title(const PowerSnapshot& s) {
  const auto b = nextDisplayPowerBoundary(s, kNow, true);
  return powerTitle(&s, PowerViewState::Reported, kNow, b);
}

constexpr auto kOn = PowerSlot::NotPlanned;
constexpr auto kOff = PowerSlot::Off;

// Countdowns with gaps in the plan (review USP-035). Now is 12:00.
static int testCountdownGaps() {
  int failed = 0;
  failed += check("gap before outage: marked",
                  title(plan({{0, 700, kOn}, {960, 1200, kOff}, {1200, 1440, kOn}}, {})) ==
                      PowerTitle::CountdownGap);
  failed += check("gap before tomorrow's outage: marked",
                  title(plan({{0, 800, kOn}}, {{0, 60, kOn}, {60, 120, kOff},
                                               {120, 1440, kOn}})) == PowerTitle::CountdownGap);
  failed += check("gap tomorrow before its outage: marked",
                  title(plan({{0, 1440, kOn}}, {{30, 60, kOn}, {60, 120, kOff},
                                                {120, 1440, kOn}})) == PowerTitle::CountdownGap);
  failed += check("whole plan up to tomorrow's outage: countdown",
                  title(plan({{0, 1440, kOn}}, {{0, 60, kOn}, {60, 120, kOff},
                                                {120, 1440, kOn}})) == PowerTitle::Countdown);
  failed += check("running outage, gap after it: plan end",
                  title(plan({{0, 600, kOn}, {600, 800, kOff}, {900, 1440, kOn}}, {})) ==
                      PowerTitle::CountdownPlanEnd);
  failed += check("running outage to midnight, no tomorrow: plan end",
                  title(plan({{0, 600, kOn}, {600, 1440, kOff}}, {})) ==
                      PowerTitle::CountdownPlanEnd);
  failed += check("running outage into known tomorrow: countdown",
                  title(plan({{0, 600, kOn}, {600, 1440, kOff}},
                             {{0, 120, kOff}, {120, 1440, kOn}})) == PowerTitle::Countdown);
  failed += check("running outage, power after it: countdown",
                  title(plan({{0, 600, kOn}, {600, 800, kOff}, {800, 1440, kOn}}, {})) ==
                      PowerTitle::Countdown);
  failed += check("coveredBetween: empty range is covered",
                  coveredBetween(day(kyivDay(kNow), {}), 100, 100));
  return failed;
}

// An old plan stays on the screen only while it is the plan of that date.
static int testKeptPlan() {
  PowerSnapshot s = plan({{0, 900, kOn}, {900, 1440, kOff}}, {{0, 1440, kOn}});
  int failed = check("fresh plan: both days are drawn",
                     powerDayKept(s, false, kNow) && powerDayKept(s, true, kNow));
  s.fresh = false;   // the last request failed
  failed += check("failed request: the plan is old",
                  powerView(s, kNow, true) == PowerViewState::Stale);
  failed += check("failed request: both days stay",
                  powerDayKept(s, false, kNow) && powerDayKept(s, true, kNow));
  failed += check("old plan: the title says so, no countdown",
                  powerTitle(&s, PowerViewState::Stale, kNow, PowerBoundary{}) ==
                      PowerTitle::Stale);
  const int64_t evening = kNow + 9 * 3600;   // 21:00 in Kyiv, the same day
  failed += check("nine hours without an answer: still drawn",
                  powerView(s, evening, true) == PowerViewState::Stale &&
                      powerDayKept(s, false, evening));
  const int64_t nextNoon = kNow + 86400;
  failed += check("the next day: yesterday's plan is not drawn as today's",
                  !powerDayKept(s, false, nextNoon) && !powerDayKept(s, true, nextNoon));
  // An old plan is only drawn, with the "now" mark: it gives no countdown.
  failed += check("old plan: no next outage is counted down",
                  !nextDisplayPowerBoundary(s, kNow, true).valid);
  failed += check("a drawn plan has the minute mark, no plan has none",
                  powerMarkerMinute(true, 12 * 3600) == 720 &&
                      powerMarkerMinute(false, 12 * 3600) == -1);
  // kNow is noon in Kyiv: the day changes 12 hours later.
  const int64_t midnight = kNow + 12 * 3600;
  failed += check("the last second of the day: today's plan is still drawn",
                  powerDayKept(s, false, midnight - 1));
  failed += check("midnight: the plan of the day that ended is not drawn",
                  !powerDayKept(s, false, midnight));
  failed += check("midnight: the plan kept for tomorrow is not shown as today's",
                  !powerDayKept(s, true, midnight));
  failed += check("a clock that is not set: nothing is drawn",
                  !powerDayKept(s, false, 0) && !powerDayKept(s, true, 0) &&
                      powerView(s, 0, true) == PowerViewState::Unknown);
  s.reportedPlan = false;
  failed += check("a plan that is not in force stays (emergency outages)",
                  powerDayKept(s, false, kNow));
  failed += check("no answer yet: nothing is drawn", !powerDayKept(PowerSnapshot{}, false, kNow));
  return failed;
}

int main() {
  int failed = testCountdownGaps();
  failed += testKeptPlan();
  failed += check("check time is 12:00 in Kyiv", kyivPowerMinute(kNow) == 720);
  failed += check("full plan, no outages", title(plan({{0, 1440, kOn}}, {{0, 1440, kOn}})) ==
                                               PowerTitle::NoOutages);
  failed += check("outage ahead: countdown", title(plan({{0, 900, kOn}, {900, 960, kOff},
                                                          {960, 1440, kOn}}, {})) ==
                                                 PowerTitle::Countdown);
  failed += check("tomorrow unknown: no more today",
                  title(plan({{0, 1440, kOn}}, {})) == PowerTitle::DoneToday);
  failed += check("gap later today: incomplete",
                  title(plan({{0, 800, kOn}, {900, 1440, kOn}}, {{0, 1440, kOn}})) ==
                      PowerTitle::Incomplete);
  failed += check("gap already over: no outages",
                  title(plan({{0, 600, kOn}, {700, 1440, kOn}}, {{0, 1440, kOn}})) ==
                      PowerTitle::NoOutages);
  failed += check("trailing gap today: incomplete",
                  title(plan({{0, 1200, kOn}}, {{0, 1440, kOn}})) == PowerTitle::Incomplete);
  failed += check("gap tomorrow: no more today",
                  title(plan({{0, 1440, kOn}}, {{0, 600, kOn}})) == PowerTitle::DoneToday);
  std::printf("%s: %d failed\n", failed ? "FAILED" : "ALL PASSED", failed);
  return failed ? 1 : 0;
}
