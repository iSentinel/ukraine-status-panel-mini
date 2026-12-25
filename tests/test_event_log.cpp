// Tries the history of events (src/MiniEventLog.h) on a computer: when a
// record is written, what it holds, and how the two files are kept.
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src -I tests/host_settings tests/test_event_log.cpp -o /tmp/test_event_log
//   /tmp/test_event_log
//
// The file system is kept in memory (tests/host_settings/LittleFS.h). Every
// check prints PASS or FAIL; the program ends with 1 when any check failed.
#include <cstdio>
#include <cstring>
#include <vector>
#include <LittleFS.h>
#include "MiniEventLog.h"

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

constexpr uint32_t kEpoch = 1798000000;   // some moment in December 2026
constexpr uint32_t kSecond = 1000, kMinute = 60000;

EventState state(Mains mains, Alert alert, MainsSource source = MainsSource::Shelly) {
  EventState out;
  out.mains = mains;
  out.alert = alert;
  out.source = source;
  return out;
}
const EventState kCalm = state(Mains::On, Alert::Clear);

/** A panel whose clock runs with millis(). */
struct Run {
  EventLog log;
  uint32_t boot = 0;   // millis() of the first step
  uint32_t at = 0;     // millis() since the first step

  uint32_t epoch() const { return kEpoch + at / 1000; }
  void step(uint32_t ms, const EventState& now) {
    at += ms;
    log.note(boot + at, epoch(), now, EventStart::PowerOn);
  }
  /** Steps of one second for `ms`. */
  void hold(uint32_t ms, const EventState& now) {
    for (uint32_t done = 0; done < ms; done += kSecond) step(kSecond, now);
  }
  const EventRecord& last() const { return log.waiting()[log.waitingCount() - 1]; }
  bool lastIs(EventKind kind, const EventState& now) const {
    return log.waitingCount() && last().kind == uint8_t(kind) && last().state == now.packed();
  }
};

/** A run that has written its first records. */
Run started(const EventState& now = kCalm) {
  Run run;
  run.step(5 * kSecond, now);
  run.log.saved(run.log.waitingCount());
  return run;
}

void format() {
  // The numbers are in files on panels and in the web page, so they stay.
  expect("the state of a record: mains, alert and source, two bits each",
         state(Mains::Off, Alert::Active, MainsSource::Ping).packed() == (2 | 2 << 2 | 2 << 4) &&
             state(Mains::On, Alert::Clear, MainsSource::Panel).packed() == (1 | 1 << 2 | 3 << 4));
  const EventRecord record = {0x04030201, 2, 0x15, 0, 0};
  // The same bytes and the same number are in tests/event_history.cjs.
  expect("the check byte of a known record", eventCheck(record) == 0xF7);
  uint8_t bytes[8];
  std::memcpy(bytes, &record, sizeof bytes);
  expect("the time has its low byte first", bytes[0] == 1 && bytes[3] == 4 && bytes[4] == 2);
}

void starts() {
  Run run;
  run.log.note(3000, 0, kCalm, EventStart::PowerOn);
  expect("nothing is written while the clock is not sure", run.log.waitingCount() == 0);
  run.step(20 * kSecond, kCalm);
  const EventRecord* records = run.log.waiting();
  expect("the first records: the start and the state now",
         run.log.waitingCount() == 2 && records[0].kind == uint8_t(EventKind::Start) &&
             run.lastIs(EventKind::Check, kCalm));
  expect("the start has the time when the panel started, not when the clock was set",
         records[0].at == kEpoch && records[1].at == kEpoch + 20);
  expect("the start says what it came after", records[0].detail == uint8_t(EventStart::PowerOn));
  expect("the records have their check bytes",
         records[0].check == eventCheck(records[0]) && records[1].check == eventCheck(records[1]));
}

void changes() {
  Run run = started();
  run.hold(10 * kMinute, kCalm);
  expect("an unchanged state writes nothing", run.log.waitingCount() == 0);
  const EventState dark = state(Mains::Off, Alert::Clear);
  run.step(kSecond, dark);
  expect("a power cut is written at once",
         run.log.waitingCount() == 1 && run.lastIs(EventKind::Change, dark) &&
             run.last().at == run.epoch());
  const EventState both = state(Mains::Off, Alert::Active);
  run.step(kSecond, both);
  expect("an alert is written with the power state next to it", run.lastIs(EventKind::Change, both));
  run.log.saved(run.log.waitingCount());
  run.hold(3600 * kSecond, both);
  expect("after an hour without a change one record says that it is still so",
         run.log.waitingCount() == 1 && run.lastIs(EventKind::Check, both));
}

void unknowns() {
  Run run = started();
  const EventState lost = state(Mains::Unknown, Alert::Clear);
  run.hold(kMinute, lost);
  run.hold(kMinute, kCalm);
  expect("a minute without an answer is no event", run.log.waitingCount() == 0);
  run.hold(kMinute, lost);
  run.step(kSecond, state(Mains::Unknown, Alert::Active));
  expect("an alert during that minute is written at once, with the last power state",
         run.log.waitingCount() == 1 && run.lastIs(EventKind::Change, state(Mains::On, Alert::Active)));
  run.hold(2 * kMinute, state(Mains::Unknown, Alert::Active));
  expect("after two minutes the power state is written as not known",
         run.log.waitingCount() == 2 && run.lastIs(EventKind::Change, state(Mains::Unknown, Alert::Active)));
}

void limits() {
  Run run = started();
  int written = 0;
  for (int i = 0; i < 1200; ++i) {
    run.step(kSecond, state(i % 2 ? Mains::On : Mains::Off, Alert::Clear));
    written += run.log.waitingCount();
    run.log.saved(run.log.waitingCount());
  }
  expect("a flickering line writes at most 30 changes in an hour", written == kEventsPerHour);
  const EventState dark = state(Mains::Off, Alert::Clear);
  run.hold(2400 * kSecond, dark);
  expect("the hourly record has the right state again",
         run.log.waitingCount() == 1 && run.lastIs(EventKind::Check, dark));

  Run full = started();
  for (int i = 0; i < 20; ++i) full.step(kSecond, state(i % 2 ? Mains::On : Mains::Off, Alert::Clear));
  expect("records that cannot be written: the newest four wait",
         full.log.waitingCount() == 4 && full.last().at == full.epoch() &&
             full.log.waiting()[0].at == full.epoch() - 3);

  // millis() starts again from 0 after 49.7 days.
  Run turn;
  turn.boot = uint32_t(0) - 30 * kMinute;
  turn.step(kSecond, kCalm);
  turn.log.saved(turn.log.waitingCount());
  turn.hold(59 * kMinute, kCalm);
  const bool early = turn.log.waitingCount() != 0;
  turn.hold(2 * kMinute, kCalm);
  expect("the hour is counted right over the turn of millis()", !early && turn.log.waitingCount() == 1);
}

void stops() {
  Run run = started();
  run.log.stop(run.epoch());
  expect("a restart or a switched-off history writes a stop", run.lastIs(EventKind::Stop, kCalm));
  run.log.saved(run.log.waitingCount());
  run.log.stop(run.epoch());
  expect("only one", run.log.waitingCount() == 0);
  run.step(kMinute, kCalm);
  expect("switched on again: the state, without a second start",
         run.log.waitingCount() == 1 && run.lastIs(EventKind::Check, kCalm));
  run.log.clear();
  expect("a deleted history has no waiting records", run.log.waitingCount() == 0);
  run.step(kSecond, kCalm);
  expect("and goes on from now", run.log.waitingCount() == 1 && run.lastIs(EventKind::Check, kCalm));
}

/** `count` records with the times from `first` on, saved one by one. */
bool fill(uint32_t first, size_t count) {
  bool ok = true;
  for (size_t i = 0; i < count; ++i) {
    EventRecord record = {uint32_t(first + i), uint8_t(EventKind::Check), 5, 0, 0};
    record.check = eventCheck(record);
    ok = saveEvents(LittleFS, &record, 1) == 1 && ok;
  }
  return ok;
}

void files() {
  constexpr size_t kInFile = kEventFileBytes / sizeof(EventRecord);
  LittleFS = HostFs();
  EventRecord part[3];
  uint8_t* out = reinterpret_cast<uint8_t*>(part);
  expect("no history: nothing to read", readEvents(LittleFS, false, 0, out, sizeof part) == 0);
  expect("records are added to the file", fill(0, 10) && LittleFS.files[USP_EVENT_FILE].size() == 80);
  expect("a part from the middle",
         readEvents(LittleFS, false, 4, out, sizeof part) == sizeof part && part[0].at == 4 && part[2].at == 6);
  expect("the last part is shorter", readEvents(LittleFS, false, 8, out, sizeof part) == 16);
  expect("whole records only", readEvents(LittleFS, false, 0, out, 15) == 8);
  expect("nothing past the end", readEvents(LittleFS, false, 10, out, sizeof part) == 0 &&
                                     readEvents(LittleFS, false, UINT32_MAX, out, sizeof part) == 0);
  expect("a full file has 2048 records", fill(10, kInFile - 10) && !LittleFS.exists(USP_EVENT_OLD_FILE) &&
                                            LittleFS.files[USP_EVENT_FILE].size() == kEventFileBytes);
  expect("then it becomes the old one", fill(kInFile, 1) && LittleFS.files[USP_EVENT_FILE].size() == 8 &&
                                            LittleFS.files[USP_EVENT_OLD_FILE].size() == kEventFileBytes);
  expect("the old file can be read", readEvents(LittleFS, true, 0, out, sizeof part) && part[0].at == 0);
  fill(kInFile + 1, kInFile);
  expect("never more than two files",
         LittleFS.files.size() == 2 && LittleFS.files[USP_EVENT_FILE].size() == 8 &&
             readEvents(LittleFS, true, 0, out, sizeof part) && part[0].at == kInFile);
  LittleFS.removesLeft = 1;
  expect("a file that cannot be deleted is reported", !deleteEvents(LittleFS) && LittleFS.files.size() == 1);
  LittleFS.removesLeft = SIZE_MAX;
  expect("a deleted history leaves no files", deleteEvents(LittleFS) && LittleFS.files.empty());
  expect("nothing to delete is no error", deleteEvents(LittleFS));
}

void damage() {
  LittleFS = HostFs();
  fill(0, 4);
  LittleFS.writeLimit = 36;   // room for half a record
  expect("a full disk is reported", !fill(4, 1));
  LittleFS.writeLimit = SIZE_MAX;
  expect("a file with half a record is put away, the next one is whole",
         fill(5, 1) && LittleFS.files[USP_EVENT_OLD_FILE].size() == 36 &&
             LittleFS.files[USP_EVENT_FILE].size() == 8);
  EventRecord part[8];
  expect("the half record is never sent",
         readEvents(LittleFS, true, 0, reinterpret_cast<uint8_t*>(part), sizeof part) == 32);
  LittleFS.files[USP_EVENT_FILE] = std::string(kEventFileBytes, 'x');
  LittleFS.renameWorks = false;
  expect("a file that cannot be put away is reported and never grows",
         !fill(6, 1) && LittleFS.files[USP_EVENT_FILE].size() == kEventFileBytes);
}
/** The times of all records in both files, the oldest first. */
std::vector<uint32_t> storedTimes() {
  std::vector<uint32_t> times;
  for (const bool old : {true, false}) {
    EventRecord record;
    for (uint32_t i = 0; readEvents(LittleFS, old, i, reinterpret_cast<uint8_t*>(&record), sizeof record); ++i)
      times.push_back(record.at);
  }
  return times;
}

/** Saves what waits, as MiniHistory does; the number of saved records. */
uint8_t saveWaiting(Run& run) {
  const uint8_t saved = saveEvents(LittleFS, run.log.waiting(), run.log.waitingCount());
  run.log.saved(saved);
  return saved;
}

/** The flash works again; its files stay. */
void goodFlash() {
  const HostFs good;
  LittleFS.writeLimit = good.writeLimit;
  LittleFS.opensLeft = good.opensLeft;
  LittleFS.commits = good.commits;
}

/**
 * Four changes wait. They are saved with a bad flash, then once more with a
 * good one. True when each record is in the history once, in the right order.
 *
 * @param stored        records that are in the file before.
 * @param expectedFirst how many records the bad flash takes.
 * @param spoil         makes the flash bad.
 */
bool savedOnce(size_t stored, uint8_t expectedFirst, void (*spoil)(HostFs&)) {
  LittleFS = HostFs();
  fill(0, stored);
  std::vector<uint32_t> times = storedTimes();
  Run run = started();
  for (int i = 0; i < 4; ++i) {
    run.step(kSecond, state(i % 2 ? Mains::On : Mains::Off, Alert::Clear));
    times.push_back(run.epoch());
  }
  spoil(LittleFS);
  const uint8_t first = saveWaiting(run);
  goodFlash();
  saveWaiting(run);
  return first == expectedFirst && run.log.waitingCount() == 0 && storedTimes() == times;
}

/** After a failed write only the records that are not in the file are tried again. */
void shortWrites() {
  constexpr size_t kInFile = kEventFileBytes / sizeof(EventRecord);
  expect("two of four records fit: each is in the history once",
         savedOnce(3, 2, [](HostFs& fs) { fs.writeLimit = 5 * 8; }));
  expect("two and a half records fit: the same",
         savedOnce(3, 2, [](HostFs& fs) { fs.writeLimit = 5 * 8 + 5; }));
  expect("closing the file loses the write: all are tried again",
         savedOnce(3, 0, [](HostFs& fs) { fs.commits = false; }));
  // A save opens the file to read its end, to write, and to read it again.
  expect("the end of the file cannot be read: nothing is written",
         savedOnce(3, 0, [](HostFs& fs) { fs.opensLeft = 0; }));
  expect("the file does not open for the write",
         savedOnce(3, 0, [](HostFs& fs) { fs.opensLeft = 1; }));
  expect("written, but it cannot be checked: found at the next try",
         savedOnce(3, 0, [](HostFs& fs) { fs.opensLeft = 2; }));
  expect("closing loses the write and it cannot be checked: written at the next try",
         savedOnce(3, 0, [](HostFs& fs) {
           fs.commits = false;
           fs.opensLeft = 2;
         }));
  expect("two and a half records fit and it cannot be checked",
         savedOnce(3, 0, [](HostFs& fs) {
           fs.writeLimit = 5 * 8 + 5;
           fs.opensLeft = 2;
         }));
  expect("a full file is put away and only three records fit",
         savedOnce(kInFile, 3, [](HostFs& fs) { fs.writeLimit = 3 * 8; }));
  expect("a full file is put away and the new one does not open",
         savedOnce(kInFile, 0, [](HostFs& fs) { fs.opensLeft = 2; }));
  expect("a full file is put away and the new one cannot be checked",
         savedOnce(kInFile, 0, [](HostFs& fs) { fs.opensLeft = 3; }));
}

/** New changes come between a write that cannot be checked and the next try. */
void changesBetweenTries() {
  LittleFS = HostFs();
  std::vector<uint32_t> times;
  Run run = started();
  const auto change = [&](int i) {
    run.step(kSecond, state(i % 2 ? Mains::On : Mains::Off, Alert::Clear));
    times.push_back(run.epoch());
  };
  for (int i = 0; i < 4; ++i) change(i);
  LittleFS.opensLeft = 1;   // there is no file yet: only the write opens it
  const uint8_t first = saveWaiting(run);
  goodFlash();
  change(4);   // the oldest waiting records give their place
  change(5);
  expect("changes between two tries: no record is lost or in the history twice",
         first == 0 && saveWaiting(run) == 4 && storedTimes() == times);
}
}  // namespace

int main() {
  format();
  starts();
  changes();
  unknowns();
  limits();
  stops();
  files();
  damage();
  shortWrites();
  changesBetweenTries();
  std::printf(failures ? "%d checks failed\n" : "All checks passed\n", failures);
  return failures ? 1 : 0;
}
