// Tries the top line of the power card (powerTitle in
// src/MiniPowerDisplayBoundary.h) on a computer. Build and run from the
// repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_power_title.cpp -o /tmp/test_power_title
//   /tmp/test_power_title
//
// Checks that "no outages" and "no more today" are said only when the
// plan has no gap from now on, and "plan incomplete" otherwise.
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

int main() {
  int failed = 0;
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
