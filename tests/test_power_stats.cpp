// Tries the totals of the mains (src/MiniPowerStats.h) on a computer.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src -I tests/host_settings tests/test_power_stats.cpp -o /tmp/test_power_stats
//   /tmp/test_power_stats
//
// Checks that midnight is found also when the clocks change, that a state
// is split at midnight, and that time without records is not counted. Every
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

void files() {
  LittleFS = HostFs();
  int count = 0;
  bool inOrder = true;
  const auto look = [&](const EventRecord& r) { inOrder = inOrder && r.at == uint32_t(count++); };
  forEachEvent(LittleFS, look);
  expect("no files: no records", count == 0);
  constexpr uint32_t kAll = kEventFileBytes / sizeof(EventRecord) + 50;
  for (uint32_t i = 0; i < kAll; ++i) {
    const EventRecord r = record(i, EventKind::Check, Mains::On);
    saveEvents(LittleFS, &r, 1);
  }
  forEachEvent(LittleFS, look);
  expect("both files are read, the older one first", inOrder && count == int(kAll));
}
}  // namespace

int main() {
  setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
  tzset();
  midnights();
  days();
  gaps();
  files();
  std::printf(failures ? "%d checks failed\n" : "All checks passed\n", failures);
  return failures ? 1 : 0;
}
