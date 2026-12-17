// Offline checks of today's mains totals and the plan comparison
// (src/MiniPowerDayStats.h), with made-up five-minute samples only.
// Build: g++ -std=c++17 -Isrc -Itests/host_include tests/test_power_day_stats.cpp
#include "MiniPowerDayStats.h"
#include "MiniFont.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
using namespace uspmini;

namespace {
// 2026-12-13 starts at 22:00 UTC the day before (Kyiv is UTC+2 in winter).
const int64_t kMidnight = dayIndex({2026, 12, 13}) * 86400 - 2 * 3600;
const uint32_t kDate = 20261213;

// Records `sample` in every five-minute step from minute `from` to `to`,
// at the last minute of each step, so each step is known to its end.
void fill(PowerHistory& history, int from, int to, MeterSample sample) {
  const int step = PowerHistory::minutes;
  for (int m = from; m < to; m += step)
    history.record(kMidnight + int64_t(m + step - 1) * 60, sample);
}

// Plan: no outage 00:00-06:00, outage 06:00-10:00, possible 10:00-12:00.
PowerDay testPlan() {
  PowerDay plan{};
  plan.count = 3;
  plan.slots[0] = {0, 360, PowerSlot::NotPlanned};
  plan.slots[1] = {360, 600, PowerSlot::Off};
  plan.slots[2] = {600, 720, PowerSlot::Possible};
  return plan;
}

// Nothing is known before anything is recorded, and nothing becomes "off".
void emptyHistory() {
  PowerHistory history;
  const auto plan = testPlan();
  const auto s = powerDayStats(history, kDate, 599, &plan);
  assert(s.total() == 600 && s.unknown == 600 && s.on == 0 && s.off == 0);
  assert(s.coverage() == 0 && !s.compared());
  assert(powerDayStats(history, kDate, -1, &plan).total() == 0);
  assert(powerDayStats(history, kDate, 1440, &plan).total() == 0);
}

// Known minutes, gaps, no replies and the comparison with the plan.
void mixedDay() {
  PowerHistory history;
  fill(history, 0, 300, MeterSample::On);        // 5 h on, as planned
  fill(history, 300, 360, MeterSample::NoReply);  // 1 h no reply: unknown
  fill(history, 360, 420, MeterSample::On);       // 1 h on, plan says off
  fill(history, 420, 600, MeterSample::Low);      // 3 h off, as planned
  fill(history, 600, 660, MeterSample::Low);      // 1 h off, plan unclear
  const auto plan = testPlan();
  const auto s = powerDayStats(history, kDate, 659, &plan);
  assert(s.total() == 660 && s.on == 360 && s.off == 240 && s.unknown == 60);
  assert(s.asPlanned == 480 && s.offPlan == 60 && s.compared());
  assert(s.coverage() == 90);  // 600 of 660 minutes
  // Without a plan the totals stay, but nothing is compared.
  const auto blind = powerDayStats(history, kDate, 659, nullptr);
  assert(blind.on == 360 && blind.off == 240 && !blind.compared());
  // Minutes after the latest sample are unknown, not a copy of the last.
  const auto later = powerDayStats(history, kDate, 719, &plan);
  assert(later.off == 240 && later.unknown == 120);
}

// The step of the last reading counts only up to that reading: one reading
// at 00:02 and no fresh check by 00:04 leaves 00:03 and 00:04 unknown.
void noFreshCheck() {
  PowerHistory history;
  history.record(kMidnight + 2 * 60, MeterSample::On);  // 00:02
  auto s = powerDayStats(history, kDate, 2, nullptr);
  assert(s.total() == 3 && s.on == 3 && s.coverage() == 100);
  s = powerDayStats(history, kDate, 4, nullptr);
  assert(s.total() == 5 && s.on == 3 && s.unknown == 2 && s.coverage() == 60);
  // Later steps without a reading stay unknown too.
  s = powerDayStats(history, kDate, 29, nullptr);
  assert(s.on == 3 && s.unknown == 27);
}

// A first reading late in the morning: everything before its step is unknown.
void lateFirstSample() {
  PowerHistory history;
  history.record(kMidnight + 9 * 3600 + 7 * 60, MeterSample::Low);  // 09:07
  const auto s = powerDayStats(history, kDate, 9 * 60 + 7, nullptr);
  assert(s.unknown == 545 && s.off == 3 && s.on == 0);  // step 09:05-09:07
}

// Several readings in one step: the last one counts for the step.
void conflictingReadings() {
  PowerHistory history;
  history.record(kMidnight + 60, MeterSample::On);       // 00:01
  history.record(kMidnight + 3 * 60, MeterSample::Low);  // 00:03
  history.record(kMidnight + 5 * 60, MeterSample::On);   // 00:05
  const auto s = powerDayStats(history, kDate, 5, nullptr);
  assert(s.off == 5 && s.on == 1 && s.unknown == 0);
  history.record(kMidnight + 9 * 60, MeterSample::NoReply);  // 00:09
  const auto t = powerDayStats(history, kDate, 9, nullptr);
  assert(t.off == 5 && t.on == 0 && t.unknown == 5);
}

// Another day's history is never counted for today.
void otherDay() {
  PowerHistory history;
  fill(history, 0, 60, MeterSample::On);
  const auto s = powerDayStats(history, kDate + 1, 59, nullptr);
  assert(s.on == 0 && s.unknown == 60);
}

// A whole day of known minutes adds up to 24 hours.
void fullDay() {
  PowerHistory history;
  fill(history, 0, 1440, MeterSample::Low);
  const auto s = powerDayStats(history, kDate, 1439, nullptr);
  assert(s.total() == 1440 && s.off == 1440 && s.coverage() == 100);
  char text[8];
  formatDayLength(text, sizeof(text), s.off);
  assert(strcmp(text, "~24:00") == 0);
}

// On the day the clocks change, the history is not kept: all unknown.
void clockChangeDay() {
  PowerHistory history;
  const int64_t start = dayIndex({2026, 10, 25}) * 86400 - 3 * 3600;
  history.record(start + 3600, MeterSample::On);
  const auto s = powerDayStats(history, 20261025, 120, nullptr);
  assert(s.on == 0 && s.unknown == 121);
}

// The IP layout: a failed check after the delay is recorded as "off" by
// hostEstimate() and counted as off, but the line says "IP ESTIMATE";
// a check without Wi-Fi is not counted at all.
void ipAndShelly() {
  MainsWatch host;
  host.note(true, 0);  // the router answered, then stopped for 2 minutes
  for (unsigned t = 15000; t <= 120000; t += 15000) host.note(false, t);
  const auto lost = hostEstimate(false, host.state(120000, 120000), true);
  const auto noWifi = hostEstimate(false, host.state(120000, 120000), false);
  assert(lost == MeterSample::Low && noWifi == MeterSample::Empty);
  PowerHistory history;
  history.record(kMidnight, lost);
  history.record(kMidnight + 5 * 60, noWifi);
  const auto s = powerDayStats(history, kDate, 9, nullptr);
  assert(s.off == 5 && s.unknown == 5);
  // Shelly: a voltage above 400 V is not believed, so it is unknown.
  history.clear();
  history.record(kMidnight, measuredPower(true, 231));
  history.record(kMidnight + 5 * 60, measuredPower(true, 401));
  const auto v = powerDayStats(history, kDate, 9, nullptr);
  assert(v.on == 5 && v.unknown == 5);
  char line[64];
  formatDayPlan(line, sizeof(line), s, Language::En, true);
  assert(strcmp(line, "OFF PLAN -  IP ESTIMATE 50%") == 0);
  formatDayPlan(line, sizeof(line), s, Language::En, false);
  assert(strcmp(line, "OFF PLAN -  DATA 50%") == 0);
}

// "Off plan" counts only known minutes with a clear plan, not the whole day.
void offPlanOnlyCompared() {
  PowerHistory history;
  fill(history, 360, 420, MeterSample::On);  // 06:00-07:00 on, plan says off
  const auto plan = testPlan();
  const auto s = powerDayStats(history, kDate, 719, &plan);
  assert(s.offPlan == 60 && s.asPlanned == 0 && s.unknown == 660);
}

// The longest lines in every language fit the 37 glyphs of one screen row
// and use only letters the panel's font has.
void linesFit() {
  PowerDayStats worst;
  worst.on = worst.off = worst.unknown = 1439;  // "23:59" everywhere
  worst.asPlanned = 1;
  worst.offPlan = 1439;
  for (auto lang : {Language::Uk, Language::Ru, Language::En}) {
    char line[64];
    formatDayTotals(line, sizeof(line), worst, lang);
    assert(glyphCount(line) <= 37 && placeGlyphsFit(line));
    for (bool ip : {false, true}) {
      formatDayPlan(line, sizeof(line), worst, lang, ip);
      assert(glyphCount(line) <= 37 && placeGlyphsFit(line));
    }
  }
}

// The exact text, and a dash when nothing could be compared.
void lineText() {
  PowerDayStats s;
  s.on = 550;
  s.off = 185;
  s.unknown = 120;
  char line[64];
  formatDayTotals(line, sizeof(line), s, Language::En);
  assert(strcmp(line, "ON ~9:10 OFF ~3:05 UNKNOWN ~2:00") == 0);
  formatDayPlan(line, sizeof(line), s, Language::En, false);
  assert(strcmp(line, "OFF PLAN -  DATA 85%") == 0);
  s.asPlanned = 500;
  s.offPlan = 40;
  formatDayPlan(line, sizeof(line), s, Language::Uk, false);
  assert(strcmp(line, "ПОЗА ПЛАНОМ ~0:40  ДАНІ 85%") == 0);
}
// The bottom line takes 8-second turns: now, totals, plan; always "now"
// without the totals or without a set clock.
void lineTurns() {
  assert(compareLine(0, true) == CompareLine::Now);
  assert(compareLine(7, true) == CompareLine::Now);
  assert(compareLine(8, true) == CompareLine::Totals);
  assert(compareLine(16, true) == CompareLine::Plan);
  assert(compareLine(24, true) == CompareLine::Now);
  assert(compareLine(86399, true) == CompareLine((86399 / 8) % 3));
  assert(compareLine(16, false) == CompareLine::Now);
  assert(compareLine(-1, true) == CompareLine::Now);
}
}  // namespace

int main() {
  emptyHistory();
  mixedDay();
  noFreshCheck();
  lateFirstSample();
  conflictingReadings();
  ipAndShelly();
  offPlanOnlyCompared();
  otherDay();
  fullDay();
  clockChangeDay();
  linesFit();
  lineText();
  lineTurns();
  printf("PASS: today's mains totals and plan comparison\n");
}
