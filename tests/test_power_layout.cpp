// Tries the outage list of the "List" layout of the Power screen
// (src/MiniPowerLayout.h) on a computer. Build and run from the repository
// folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_power_layout.cpp -o /tmp/test_power_layout
//   /tmp/test_power_layout
//
// Checks that outages already over are left out, that touching pieces of
// the same kind join into one outage, that 3 outages fill the 3 rows, that
// with 4 or more the last row counts the rest, and that tomorrow's
// outages come after today's. Also checks that an outage across midnight
// is one row, and that a plan with a gap is not called complete.
// Last, checks the sizes of the screen with and without "large cells".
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

static int testMidnight() {
  int failed = 0;
  // 22:00-24:00 today and 00:00-02:00 tomorrow: one outage, 4 hours.
  const PowerDay today = day({{0, 1320, kOn}, {1320, 1440, kOff}});
  const PowerDay next = day({{0, 120, kOff}, {120, 600, kOn}, {600, 660, kMaybe}, {660, 1440, kOn}});
  PowerEventList l = powerEvents(&today, &next, 1000);
  failed += check("midnight: one outage", l.shown == 2 && l.more == 0);
  failed += check("midnight: 22:00 to 02:00", l.items[0].start == 1320 && l.items[0].end == 1560 &&
                                                 !l.items[0].tomorrow);
  failed += check("midnight: next outage stays", l.items[1].start == 600 && l.items[1].tomorrow);
  // A possible outage after midnight is another kind: two rows.
  const PowerDay maybe = day({{0, 120, kMaybe}, {120, 1440, kOn}});
  l = powerEvents(&today, &maybe, 1000);
  failed += check("midnight: other kind stays apart", l.shown == 2 && l.items[0].end == 1440);
  // Tomorrow unknown: the outage ends at midnight as far as the plan says.
  l = powerEvents(&today, nullptr, 1000);
  failed += check("midnight: unknown tomorrow", l.shown == 1 && l.items[0].end == 1440);
  return failed;
}

static int testComplete() {
  int failed = 0;
  const PowerDay full = day({{0, 1440, kOn}});
  const PowerDay holes = day({{0, 600, kOn}, {700, 1440, kOn}});
  failed += check("whole day covered", uspmini::coveredFrom(full, 0));
  failed += check("gap found", !uspmini::coveredFrom(holes, 0));
  failed += check("gap already over", uspmini::coveredFrom(holes, 700));
  failed += check("empty day not covered", !uspmini::coveredFrom(day({}), 0));
  failed += check("midnight always covered", uspmini::coveredFrom(day({}), 1440));
  PowerEventList l = powerEvents(&full, &full, 100);
  failed += check("full plan is complete", l.shown == 0 && l.complete);
  l = powerEvents(&holes, &full, 100);
  failed += check("gap today: not complete", l.shown == 0 && !l.complete);
  l = powerEvents(&full, &holes, 100);
  failed += check("gap tomorrow: not complete", !l.complete);
  l = powerEvents(&full, nullptr, 100);
  failed += check("tomorrow unknown: today complete", l.complete);
  return failed;
}

static int testLayoutValues() {
  int failed = 0;
  failed += check("layouts 0..2 are valid", uspmini::validPowerLayout(0) &&
                                                uspmini::validPowerLayout(1) &&
                                                uspmini::validPowerLayout(2));
  failed += check("other layouts are refused", !uspmini::validPowerLayout(-1) &&
                                                   uspmini::validPowerLayout(3) && uspmini::validPowerLayout(4) &&
                                                   !uspmini::validPowerLayout(5) &&
                                                   !uspmini::validPowerLayout(6));
  // Settings of a version that had the statistics may still name them.
  failed += check("the retired layout is accepted, others are not",
                  uspmini::acceptedPowerLayout(5) && uspmini::acceptedPowerLayout(4) &&
                      !uspmini::acceptedPowerLayout(6) && !uspmini::acceptedPowerLayout(-1));
  using uspmini::PowerLayout;
  using uspmini::replacedStatsLayout;
  failed += check("statistics become today: Shelly, ping, or the usual look",
                  replacedStatsLayout(true, true) == uint8_t(PowerLayout::Compare) &&
                      replacedStatsLayout(false, true) == uint8_t(PowerLayout::CompareHost) &&
                      replacedStatsLayout(false, false) == uint8_t(PowerLayout::Bands));
  return failed;
}

// Bottom row used by the hour grid, counting the white frame of the
// current hour that is drawn 1 point round its cell.
static int gridFrameEnd(const uspmini::PowerGeometry& g) {
  return g.cellY + 3 * g.cellH + 2 * uspmini::kPowerCellGap;
}

static int testGeometry() {
  using uspmini::PowerLargeCells;
  using uspmini::PowerLayout;
  using uspmini::powerGeometry;
  int failed = 0;
  // Without "large cells", and in the other layouts, nothing changes.
  for (const auto layout : {PowerLayout::Bands, PowerLayout::List, PowerLayout::Grid}) {
    const PowerLargeCells large{layout != PowerLayout::Grid, false, false};
    const auto g = powerGeometry(layout, large, false);
    failed += check("usual screen unchanged", g.cardH == 72 && g.progress && g.note &&
                                                  g.cellY == 102 && g.cellH == 24 &&
                                                  g.bottomLine);
  }
  // Large cells, no bar, no note, no tomorrow: 26 x 35, right above the footer.
  auto g = powerGeometry(PowerLayout::Grid, {true, false, false}, false);
  failed += check("large cells: no progress bar", !g.progress && g.cardH == 58);
  failed += check("large cells: 35 points high", g.cellH == 35 && g.cellY == 88);
  failed += check("large cells: no bottom line", !g.bottomLine && !g.note);
  failed += check("large cells: above the footer", gridFrameEnd(g) <= 197);
  failed += check("large cells: below the card",
                  g.cellY - 1 > uspmini::kPowerCardTop + g.cardH);
  // With tomorrow's band the cells leave its row free.
  g = powerGeometry(PowerLayout::Grid, {true, false, false}, true);
  failed += check("with tomorrow: 29 points high", g.cellH == 29 && g.bottomLine);
  failed += check("with tomorrow: above its band",
                  gridFrameEnd(g) < uspmini::kPowerBottomLineY - 3);
  // The note keeps the bottom line even without tomorrow's plan.
  g = powerGeometry(PowerLayout::Grid, {true, false, true}, false);
  failed += check("note: bottom line kept", g.bottomLine && g.note && g.cellH == 29);
  // The progress bar keeps the tall card; the cells get what is left.
  g = powerGeometry(PowerLayout::Grid, {true, true, false}, false);
  failed += check("bar: tall card, 30 points", g.progress && g.cardH == 72 &&
                                                   g.cellY == 102 && g.cellH == 30);
  failed += check("bar: above the footer", gridFrameEnd(g) <= 197);
  g = powerGeometry(PowerLayout::Grid, {true, true, true}, true);
  failed += check("bar and note: as the usual grid", g.cellH == 24 && g.bottomLine);
  return failed;
}

int main() {
  const int failed = testFourOutages() + testThreeAndJoin() + testTomorrow() +
                     testMidnight() + testComplete() + testLayoutValues() +
                     testGeometry();
  std::printf("%s: %d failed\n", failed ? "FAILED" : "ALL PASSED", failed);
  return failed ? 1 : 0;
}
