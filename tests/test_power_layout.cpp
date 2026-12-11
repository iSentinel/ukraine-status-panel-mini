// Tries the outage list of the "List" layout of the Power screen
// (src/MiniPowerLayout.h) on a computer. Build and run from the repository
// folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_power_layout.cpp -o /tmp/test_power_layout
//   /tmp/test_power_layout
//
// Checks that outages already over are left out, that touching pieces of
// the same kind join into one outage, that 3 outages fill the 3 rows, that
// with 4 or more the last row counts the rest, and that tomorrow's
// outages come after today's.
#include <cstdio>
#include <initializer_list>
#include "MiniPowerLayout.h"

using uspmini::PowerDay;
using uspmini::PowerEventList;
using uspmini::PowerInterval;
using uspmini::PowerSlot;
using uspmini::powerEvents;

// Prints one check and gives 1 when it failed.
static int check(const char* name, bool ok) {
  std::printf("%-44s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

// A day made of the given intervals (start and end in minutes).
static PowerDay day(std::initializer_list<PowerInterval> slots) {
  PowerDay d;
  d.date = 1;
  for (const auto& s : slots) d.slots[d.count++] = s;
  return d;
}

constexpr auto kOn = PowerSlot::NotPlanned;
constexpr auto kOff = PowerSlot::Off;
constexpr auto kMaybe = PowerSlot::Possible;

// Four outages in one day, with power on between them: 8 intervals.
static const PowerDay kFour = day({{0, 120, kOff},     {120, 360, kOn},
                                   {360, 600, kOff},   {600, 840, kOn},
                                   {840, 1080, kOff},  {1080, 1200, kOn},
                                   {1200, 1320, kMaybe}, {1320, 1440, kOn}});

static int testFourOutages() {
  int failed = 0;
  // During the first outage all four are listed: two rows and "2 more".
  PowerEventList l = powerEvents(&kFour, nullptr, 60);
  failed += check("4 coming: 2 rows + 2 more", l.shown == 2 && l.more == 2);
  failed += check("4 coming: nearest first", l.items[0].start == 0 && l.items[1].start == 360);
  // After the first one, three are left: they fill the three rows.
  l = powerEvents(&kFour, nullptr, 200);
  failed += check("3 left: 3 rows, no more row", l.shown == 3 && l.more == 0);
  // During the third outage: it and the fourth one are left.
  l = powerEvents(&kFour, nullptr, 900);
  failed += check("running outage is listed", l.shown == 2 && l.more == 0 &&
                                               l.items[0].start == 840);
  failed += check("possible outage keeps its kind", l.items[1].kind == kMaybe);
  // At the very end of an outage it is over (the end is not included).
  l = powerEvents(&kFour, nullptr, 1320);
  failed += check("end minute is not included", l.shown == 0 && l.more == 0);
  return failed;
}

static int testThreeAndJoin() {
  int failed = 0;
  // Three outages fill the three rows, no "more" row.
  const PowerDay three = day({{60, 120, kOff}, {300, 360, kOff}, {600, 660, kOff}});
  PowerEventList l = powerEvents(&three, nullptr, 0);
  failed += check("3 coming: 3 rows, no more row", l.shown == 3 && l.more == 0);
  // 16:00-18:00 and 18:00-20:00 are one outage 16:00-20:00.
  const PowerDay split = day({{960, 1080, kOff}, {1080, 1200, kOff}});
  l = powerEvents(&split, nullptr, 0);
  failed += check("touching pieces join", l.shown == 1 && l.items[0].end == 1200);
  // A gap between two pieces is no information: they stay apart.
  const PowerDay gap = day({{960, 1080, kOff}, {1090, 1200, kOff}});
  l = powerEvents(&gap, nullptr, 0);
  failed += check("gap keeps pieces apart", l.shown == 2);
  // Planned and possible pieces that touch stay apart too.
  const PowerDay mixed = day({{960, 1080, kOff}, {1080, 1200, kMaybe}});
  l = powerEvents(&mixed, nullptr, 0);
  failed += check("other kind keeps pieces apart", l.shown == 2);
  return failed;
}

static int testTomorrow() {
  int failed = 0;
  const PowerDay today = day({{1200, 1320, kOff}});
  const PowerDay next = day({{120, 240, kOff}, {600, 720, kOff}});
  PowerEventList l = powerEvents(&today, &next, 1000);
  failed += check("today first, then tomorrow", l.shown == 3 && !l.items[0].tomorrow &&
                                                    l.items[1].tomorrow && l.items[2].tomorrow);
  // Late evening: today is over, tomorrow's outages are all listed.
  l = powerEvents(&today, &next, 1400);
  failed += check("after today: tomorrow only", l.shown == 2 && l.items[0].start == 120);
  // Tomorrow is not known: nothing is added for it.
  l = powerEvents(&today, nullptr, 1400);
  failed += check("unknown tomorrow adds nothing", l.shown == 0 && l.more == 0);
  return failed;
}

static int testLayoutValues() {
  int failed = 0;
  failed += check("layouts 0..2 are valid", uspmini::validPowerLayout(0) &&
                                                uspmini::validPowerLayout(1) &&
                                                uspmini::validPowerLayout(2));
  failed += check("other layouts are refused", !uspmini::validPowerLayout(-1) &&
                                                   !uspmini::validPowerLayout(3));
  return failed;
}

int main() {
  const int failed = testFourOutages() + testThreeAndJoin() + testTomorrow() +
                     testLayoutValues();
  std::printf("%s: %d failed\n", failed ? "FAILED" : "ALL PASSED", failed);
  return failed ? 1 : 0;
}
