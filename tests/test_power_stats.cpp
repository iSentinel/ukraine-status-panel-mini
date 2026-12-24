// Tries the totals of the mains (src/MiniPowerStats.h) on a computer.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src -I tests/host_settings tests/test_power_stats.cpp -o /tmp/test_power_stats
//   /tmp/test_power_stats
//
// Checks that midnight is found also when the clocks change, that a state
// is split at midnight, that time without records is not counted, and that
// a full history is read in small steps which never hold up the panel. Every
// check prints PASS or FAIL; the program ends with 1 when any check failed.
#include <cstdio>
#include <cstdlib>
#include <LittleFS.h>
#include "MiniPowerStats.h"

using namespace uspmini;

HostFs LittleFS;
HostEsp ESP;
HostSerial Serial;

namespace {
int failures = 0;

void expect(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++failures;
}

constexpr uint32_t kHour = 3600, kDay = 86400;
constexpr uint32_t kToday = 1798063200;   // 24.12.2026 00:00 in Kyiv
constexpr uint32_t kNow = kToday + 12 * kHour;

EventRecord record(uint32_t at, EventKind kind, Mains mains) {
  EventRecord out = {at, uint8_t(kind), uint8_t(mains), 0, 0};
  out.check = eventCheck(out);
  return out;
}

/** The panel saw `mains` from `from` to `to`: a change, then a record an hour. */
void seen(StatsCounter& counter, uint32_t from, uint32_t to, Mains mains) {
  counter.add(record(from, EventKind::Change, mains));
  for (uint32_t at = from + kHour; at < to; at += kHour)
    counter.add(record(at, EventKind::Check, mains));
}

void midnights() {
  const StatsBounds bounds = statsBounds(time_t(kNow));
  expect("midnight in Kyiv", bounds.days[0] == kToday && bounds.days[6] == kToday - 6 * kDay);
  expect("30 days with today", bounds.period == kToday - 29 * kDay);
  // Clocks go forward on 28.03.2027 and back on 31.10.2027.
  const uint32_t spring = 1806184800;   // 28.03.2027 00:00 in Kyiv
  expect("a day of 23 hours", dayStart(time_t(spring + 30 * kHour), 1) == spring &&
                                  dayStart(time_t(spring + 30 * kHour), 0) == spring + 23 * kHour);
  const uint32_t autumn = 1824930000;   // 31.10.2027 00:00 in Kyiv
  expect("a day of 25 hours", dayStart(time_t(autumn + 30 * kHour), 1) == autumn &&
                                  dayStart(time_t(autumn + 30 * kHour), 0) == autumn + 25 * kHour);
}

void days() {
  StatsCounter counter(statsBounds(time_t(kNow)));
  counter.add(record(kToday - 2 * kDay, EventKind::Start, Mains::Unknown));
  seen(counter, kToday - 2 * kDay, kToday - 2 * kHour, Mains::On);
  seen(counter, kToday - 2 * kHour, kToday + 3 * kHour, Mains::Off);
  seen(counter, kToday + 3 * kHour, kNow, Mains::On);
  const PowerStats& stats = counter.finish();
  expect("an outage over midnight belongs to both days",
         stats.days[0].off == 3 * kHour && stats.days[1].off == 2 * kHour);
  expect("time with power", stats.days[0].on == 9 * kHour && stats.days[1].on == 22 * kHour &&
                                stats.days[2].on == kDay);
  expect("days before the history are not known", !stats.days[3].known());
  expect("the long total", stats.period.off == 5 * kHour && stats.period.on == 55 * kHour);
}

void gaps() {
  StatsCounter counter(statsBounds(time_t(kNow)));
  counter.add(record(kToday, EventKind::Check, Mains::Off));
  // The panel lost its own power and started five hours later.
  counter.add(record(kToday + 5 * kHour, EventKind::Start, Mains::Unknown));
  counter.add(record(kToday + 5 * kHour, EventKind::Check, Mains::On));
  counter.add(record(kToday + 6 * kHour, EventKind::Stop, Mains::On));
  counter.add(record(kToday + 8 * kHour, EventKind::Check, Mains::Off));
  const PowerStats& stats = counter.finish();
  expect("nothing is known up to a start and after a stop", stats.days[0].on == kHour);
  expect("the last state holds 65 minutes, not for ever", stats.days[0].off == kEventHoldSec);

  StatsCounter odd(statsBounds(time_t(kNow)));
  odd.add(record(kToday, EventKind::Check, Mains::Unknown));
  EventRecord damaged = record(kToday + 600, EventKind::Change, Mains::Off);
  damaged.state ^= 1;
  odd.add(damaged);
  odd.add(record(kToday + kHour, EventKind::Change, Mains::On));
  odd.add(record(kToday + kHour / 2, EventKind::Change, Mains::Off));   // the clock was set back
  odd.add(record(kToday + kHour / 2 + 60, EventKind::Stop, Mains::Off));
  const PowerStats& rest = odd.finish();
  expect("not known, damaged and backward records add nothing",
         rest.days[0].on == 0 && rest.days[0].off == 60);
  expect("no records: nothing is known", !StatsCounter(statsBounds(time_t(kNow))).finish().period.known());
}

/** One record saved in the history. */
void store(uint32_t at, EventKind kind, Mains mains) {
  const EventRecord r = record(at, kind, mains);
  saveEvents(LittleFS, &r, 1);
}

constexpr int kFullSteps = 2 * (kEventFileBytes / sizeof(EventRecord) / kStatsPart + 1);

/** Steps until new totals are ready; 0 when none came in 200 steps. */
int stepsToCount(StatsKeeper& keeper, uint32_t ms, uint32_t epoch) {
  const uint8_t before = keeper.revision();
  for (int step = 1; step <= 200; ++step) {
    keeper.step(LittleFS, ms, time_t(epoch));
    if (keeper.revision() != before) return step;
  }
  return 0;
}

/** Two full files: a record a minute, the power is off all the time. */
void fullHistory() {
  LittleFS = HostFs();
  constexpr uint32_t kAll = 2 * kEventFileBytes / sizeof(EventRecord);
  for (uint32_t i = 0; i < kAll; ++i) store(kNow - 60 * (kAll - i), EventKind::Check, Mains::Off);
}

void fullCount() {
  fullHistory();
  StatsKeeper keeper;
  LittleFS.opens = LittleFS.bytesRead = 0;
  size_t mostOpens = 0, mostBytes = 0;
  int steps = 0;
  while (!keeper.revision() && steps < 200) {
    const size_t opens = LittleFS.opens, bytes = LittleFS.bytesRead;
    keeper.step(LittleFS, 1000, time_t(kNow));
    ++steps;
    if (LittleFS.opens - opens > mostOpens) mostOpens = LittleFS.opens - opens;
    if (LittleFS.bytesRead - bytes > mostBytes) mostBytes = LittleFS.bytesRead - bytes;
  }
  expect("a full history of 32 KB: one file and 512 bytes in a step",
         mostOpens == 1 && mostBytes == 512 && LittleFS.bytesRead == 2 * kEventFileBytes);
  expect("and a known number of steps", steps > 0 && steps <= kFullSteps);
  expect("both files are counted", keeper.totals().period.off == 2 * 2048 * 60);
}

void recounts() {
  fullHistory();
  StatsKeeper keeper;
  stepsToCount(keeper, 1000, kNow);
  LittleFS.opens = 0;
  for (uint32_t ms = 1000; ms < 1000 + kStatsAgainMs; ms += 1000) keeper.step(LittleFS, ms, time_t(kNow));
  expect("no new records: the files are not read for ten minutes", LittleFS.opens == 0);
  expect("then once more", stepsToCount(keeper, 1000 + kStatsAgainMs, kNow + 600) > 0);

  // A record that comes in the middle of a count, with a full file.
  keeper.changed();
  for (int i = 0; i < 10; ++i) keeper.step(LittleFS, 700000, time_t(kNow));
  const uint32_t before = keeper.totals().period.off;
  store(kNow, EventKind::Change, Mains::On);
  keeper.changed();
  expect("during a count the last totals stay", keeper.totals().period.off == before && before);
  expect("a new record starts the count again", stepsToCount(keeper, 700000, kNow + 60) > 0 &&
                                                     keeper.totals().days[0].on == 60);
}

void newDay() {
  LittleFS = HostFs();
  store(kToday + 23 * kHour, EventKind::Check, Mains::Off);
  StatsKeeper keeper;
  const uint32_t late = kToday + kDay - 30;
  stepsToCount(keeper, 1000, late);
  expect("before midnight", keeper.totals().days[0].off == kHour - 30);
  keeper.step(LittleFS, 2000, time_t(late + 1));
  LittleFS.opens = 0;
  expect("at midnight a new count begins at once", stepsToCount(keeper, 40000, kToday + kDay + 5) > 0);
  expect("yesterday is yesterday", keeper.totals().days[0].off == 5 && keeper.totals().days[1].off == kHour);
}

void deleted() {
  fullHistory();
  StatsKeeper keeper;
  stepsToCount(keeper, 1000, kNow);
  const uint8_t shown = keeper.revision();
  deleteEvents(LittleFS);
  keeper.clear();
  // No step has run: the next count may have to wait for an alert check.
  expect("a deleted history: the totals are gone at once",
         !keeper.totals().period.known() && !keeper.totals().days[0].known());
  expect("and the screen is told", keeper.revision() != shown);
  stepsToCount(keeper, 2000, kNow);
  expect("the next count finds nothing", !keeper.totals().period.known());
}

void failedWrites() {
  LittleFS = HostFs();
  store(kToday, EventKind::Check, Mains::Off);
  StatsKeeper keeper;
  stepsToCount(keeper, 1000, kNow);
  LittleFS.writeLimit = 12;   // the disk is full: half a record
  store(kToday + kHour, EventKind::Check, Mains::Off);
  keeper.interrupt();
  LittleFS.opens = 0;
  for (int i = 0; i < 100; ++i) keeper.step(LittleFS, 2000, time_t(kNow));
  expect("a failed write alone starts no count", LittleFS.opens == 0);
  keeper.changed();
  keeper.step(LittleFS, 2000, time_t(kNow));   // the older file is done, the newer one is not
  LittleFS.writeLimit = SIZE_MAX;
  store(kToday + kHour, EventKind::Check, Mains::Off);   // puts the damaged file away
  keeper.interrupt();
  expect("files that moved during a count: it begins again", stepsToCount(keeper, 3000, kNow) > 0);
  expect("every whole record counts once",
         keeper.totals().days[0].off == kHour + kEventHoldSec);
}
}  // namespace

int main() {
  setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
  tzset();
  midnights();
  days();
  gaps();
  fullCount();
  recounts();
  newDay();
  deleted();
  failedWrites();
  std::printf(failures ? "%d checks failed\n" : "All checks passed\n", failures);
  return failures ? 1 : 0;
}
