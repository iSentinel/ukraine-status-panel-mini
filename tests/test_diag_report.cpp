// Checks the text of a report of the diagnostic firmware and the times when
// reports are made and sent (src/MiniDiagReport.h).
//
// Build and run from the repository folder (ArduinoJson 7.4.3 in $AJ):
//   g++ -std=c++17 -Wall -Wextra -I src -I $AJ tests/test_diag_report.cpp -o /tmp/test_diag_report
//   /tmp/test_diag_report [folder]
//
// With a folder the reports are written there as well, to try them on the
// server (docs/DIAG_FIRMWARE.md). Every check prints PASS or FAIL; the
// program ends with 1 when any check failed.
#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>
#include <string>
#include "MiniDiagReport.h"

using namespace uspmini;

namespace {
int failures = 0;
void expect(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++failures;
}

void line(unsigned i, char* out, unsigned size) { snprintf(out, size, "b%u +65535s apclient %u", i % 8, 200 + i); }

/** The usual report of a healthy panel. */
DiagData usual() {
  DiagData d;
  for (uint8_t i = 0; i < 16; ++i) d.state.id[i] = i;
  d.state.boot = 7;
  d.state.starts = 1;
  d.sec = d.up = 900;
  d.start = RestartWhy::Update;
  d.free = 21400;
  d.low = 9200;
  d.block = 15200;
  d.rssi = -61;
  d.channel = 3;
  d.now.checks = 60;
  d.now.good = 59;
  d.now.fails[uint8_t(Source::Weather)] = 3;
  d.before.fails[uint8_t(Source::Weather)] = 1;
  d.now.unsent = 7;
  d.before.unsent = 5;
  d.now.steps[uint8_t(FailStep::PutOff)] = 2;
  d.on = 1u << DiagAlerts | 1u << DiagHistory;
  d.epoch = 1800000000;
  return d;
}

/** The longest report there can be: every number at its largest. */
DiagData longest() {
  DiagData d = usual();
  const uint32_t most = UINT32_MAX;
  d.state.boot = d.n = d.sec = d.up = d.free = d.low = d.block = d.stack = most;
  d.state.starts = d.state.crashes = UINT16_MAX;
  d.start = RestartWhy::RescueEnd;
  d.rssi = -127;
  d.channel = 200;
  d.reason = 255;
  d.longestSec = d.lateMs = most;
  d.on = UINT16_MAX;
  d.before = DiagCounters{};
  d.now.drops = d.now.reordered = d.now.lost = d.now.skips = most;
  d.now.checks = d.now.good = d.now.memory = most;
  for (uint16_t& count : d.now.fails) count = UINT16_MAX;
  d.now.unsent = UINT16_MAX;
  for (uint16_t& count : d.now.steps) count = UINT16_MAX;
  d.crashed = d.crash.hasRegisters = d.crash.hasDetail = d.crash.uptimeKnown = true;
  d.crash.code = 254;
  d.crash.uptimeS = d.crash.exccause = d.crash.epc1 = d.crash.excvaddr = most;
  for (uint32_t& address : d.crash.trace) address = most;
  d.hourCount = kDiagHours;
  for (DiagHour& hour : d.hours) hour = {1, UINT16_MAX, UINT8_MAX, 1};
  d.lines = 31;
  d.line = line;
  return d;
}

std::string text(const DiagData& d, const char* commit = "f6ddc6a4aa-dirty") {
  char out[kDiagReportMax + 1];
  const size_t size = writeDiagReport(d, "ultra", "0.7.0-diag", commit, out, sizeof out);
  return size == strlen(out) ? std::string(out, size) : "wrong length";
}

void save(const char* folder, const char* name, const std::string& report) {
  if (!folder) return;
  std::FILE* file = std::fopen((std::string(folder) + "/" + name).c_str(), "w");
  if (!file) return;
  std::fputs(report.c_str(), file);
  std::fclose(file);
}

void usualReport(const char* folder) {
  const std::string report = text(usual());
  save(folder, "usual.json", report);
  JsonDocument doc;
  expect("the usual report is JSON", !deserializeJson(doc, report));
  expect("the number of the panel", doc["id"] == "000102030405060708090a0b0c0d0e0f");
  expect("the build is 8 digits of the commit", doc["build"] == "f6ddc6a4");
  expect("why it started", doc["start"] == "update");
  expect("only the growth of a counter", doc["fails"]["weather"] == 2 && doc["fails"].size() == 1);
  expect("the step has the name that /api/status uses", doc["steps"]["putOff"] == 2);
  expect("requests that were not sent", doc["unsent"] == 2);
  expect("the features in use", doc["on"].size() == 2 && doc["on"][1] == "history");
  expect("no crash, no hours, no journal: no such fields",
         doc["crash"].isNull() && doc["offline"].isNull() && doc["wifi"]["log"].isNull());
  deserializeJson(doc, text(usual(), "unknown"));
  expect("a build without a commit", doc["build"] == "00000000");
}

void longestReport(const char* folder) {
  const std::string report = text(longest());
  save(folder, "longest.json", report);
  JsonDocument doc;
  expect("the longest report is JSON", !deserializeJson(doc, report));
  expect("and the server takes its size", report.size() <= kDiagReportMax);
  std::printf("      %zu bytes, %zu hours, %zu lines\n", report.size(), doc["offline"].size(),
              doc["wifi"]["log"].size());
  expect("the crash is whole", doc["crash"]["trace"].size() == CRASH_TRACE_WORDS);
  expect("and the requests not sent", doc["unsent"] == UINT16_MAX);
  expect("all sources and steps", doc["fails"].size() == kSourceCount && doc["steps"].size() == kFailStepCount);
  const size_t lines = doc["wifi"]["log"].size();
  expect("some of the journal, and it ends with the newest line",
         lines >= 4 && doc["wifi"]["log"][lines - 1] == "b6 +65535s apclient 230");
  expect("at most 31 days", doc["sec"] == 31 * 86400);
}

void hoursAndJournal() {
  DiagData d = usual();
  d.hourCount = 3;
  for (uint8_t i = 0; i < 3; ++i) d.hours[i] = {d.epoch - (3 - i) * 3600u, uint16_t(9000 + i), i, i == 0};
  d.lines = 2;
  d.line = line;
  JsonDocument doc;
  deserializeJson(doc, text(d));
  expect("hours offline, the newest first",
         doc["offline"].size() == 3 && doc["offline"][0][0] == 1 && doc["offline"][0][1] == 9002 &&
             doc["offline"][2][0] == 3 && doc["offline"][2][3] == 1);
  expect("the journal, the oldest first", doc["wifi"]["log"][0] == "b0 +65535s apclient 200" &&
                                              doc["wifi"]["log"].size() == 2);
  char small[100];
  expect("no room: no report, not a part of one",
         writeDiagReport(d, "ultra", "0.7.0", "f6ddc6a4", small, sizeof small) == 0);
}

void answers() {
  expect("204: taken", diagAnswer(204) == DiagAnswer::Taken);
  expect("a report that is not allowed is dropped",
         diagAnswer(400) == DiagAnswer::Refused && diagAnswer(413) == DiagAnswer::Refused);
  bool later = true;
  for (int status : {-11, -1, 0, 200, 403, 429, 500, 503}) later = later && diagAnswer(status) == DiagAnswer::Later;
  expect("anything else: later", later);
}

void times() {
  constexpr uint32_t kMin = 60000;
  DiagTimer timer;
  expect("nothing in the first 3 minutes", !timer.makeDue(3 * kMin - 1, false) && !timer.sendDue(3 * kMin - 1));
  expect("then the first report", timer.makeDue(3 * kMin, false) && timer.sendDue(3 * kMin));
  expect("not while one waits", !timer.makeDue(3 * kMin, true));
  timer.made(3 * kMin);
  timer.answered(3 * kMin, DiagAnswer::Taken);
  expect("the next in 15 minutes", !timer.makeDue(18 * kMin - 1, false) && timer.makeDue(18 * kMin, false));
  uint32_t now = 18 * kMin;
  bool grows = true;
  for (uint32_t pause : {15, 30, 60, 60}) {
    timer.answered(now, DiagAnswer::Later);
    grows = grows && !timer.sendDue(now + pause * kMin - 1) && timer.sendDue(now + pause * kMin);
    now += pause * kMin;
  }
  expect("failures: 15 minutes, 30 minutes, then every hour", grows);
  timer.hurry();
  expect("a button does not wait for a long pause", timer.sendDue(now + 1));
  timer.answered(now, DiagAnswer::Taken);
  timer.hurry();
  expect("but at most one request a minute", !timer.sendDue(now + kMin) && timer.sendDue(now + kDiagGapMs));
  timer.answered(now, DiagAnswer::Later);
  expect("after a good answer the pauses start anew", timer.sendDue(now + 15 * kMin));
}
}  // namespace

int main(int argc, char** argv) {
  const char* folder = argc > 1 ? argv[1] : nullptr;
  usualReport(folder);
  longestReport(folder);
  hoursAndJournal();
  answers();
  times();
  if (failures) std::printf("%d checks failed\n", failures);
  return failures ? 1 : 0;
}
