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

// Records `sample` in every five-minute bin from minute `from` to `to`.
void fill(PowerHistory& history, int from, int to, MeterSample sample) {
  for (int m = from; m < to; m += PowerHistory::minutes)
    history.record(kMidnight + int64_t(m) * 60, sample);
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

// The current five-minute bin counts only up to the current minute.
void partialBin() {
  PowerHistory history;
  history.record(kMidnight + 2 * 60, MeterSample::On);  // 00:02
  const auto s = powerDayStats(history, kDate, 2, nullptr);
  assert(s.total() == 3 && s.on == 3 && s.coverage() == 100);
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
  assert(strcmp(text, "24:00") == 0);
}

// On the day the clocks change, the history is not kept: all unknown.
void clockChangeDay() {
  PowerHistory history;
  const int64_t start = dayIndex({2026, 10, 25}) * 86400 - 3 * 3600;
  history.record(start + 3600, MeterSample::On);
  const auto s = powerDayStats(history, 20261025, 120, nullptr);
  assert(s.on == 0 && s.unknown == 121);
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
    formatDayPlan(line, sizeof(line), worst, lang);
    assert(glyphCount(line) <= 37 && placeGlyphsFit(line));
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
  assert(strcmp(line, "ON 9:10  OFF 3:05  UNKNOWN 2:00") == 0);
  formatDayPlan(line, sizeof(line), s, Language::En);
  assert(strcmp(line, "OFF PLAN -  DATA 85%") == 0);
  s.asPlanned = 500;
  s.offPlan = 40;
  formatDayPlan(line, sizeof(line), s, Language::Uk);
  assert(strcmp(line, "ПОЗА ПЛАНОМ 0:40  ДАНІ 85%") == 0);
}
}  // namespace

int main() {
  emptyHistory();
  mixedDay();
  partialBin();
  otherDay();
  fullDay();
  clockChangeDay();
  linesFit();
  lineText();
  printf("PASS: today's mains totals and plan comparison\n");
}
