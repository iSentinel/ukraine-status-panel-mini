// Tries the event history as the panel runs it (src/MiniHistory.cpp) on a
// computer: made-up alert checks every 15 seconds, a slow file system and a
// flash that refuses writes. Neither may keep an alert check waiting.
//
// Build and run from the repository folder (ArduinoJson 7.4.3 in $AJ):
//   g++ -std=c++17 -Wall -Wextra -I src -I tests/host_settings -I $AJ tests/test_history_service.cpp -o /tmp/test_history_service
//   /tmp/test_history_service
//
// Every check prints PASS or FAIL; the program ends with 1 when any check
// failed.
#include <cstdio>
#include <cstdlib>
#include "MiniHistory.cpp"

using namespace uspmini;

HostFs LittleFS;
HostEsp ESP;
HostSerial Serial;

namespace {
constexpr uint32_t kAlertEvery = 15000;   // time between two alert checks
constexpr uint32_t kEpoch = 1798106400;   // 24.12.2026 12:00 in Kyiv

uint32_t alertDue = 0;       // millis() of the next alert check
uint32_t alertLate = 0;      // the longest an alert check had to wait
int failures = 0;

void expect(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++failures;
}
}  // namespace

// The parts of the panel that the history asks.
bool clockTrusted() { return true; }
RestartWhy appRestartWhy() { return RestartWhy::AfterCrash; }
static WifiLosses wifiNow;
WifiLosses netWifiLosses() { return wifiNow; }
extern "C" time_t time(time_t* out) noexcept {
  const time_t now = time_t(kEpoch + hostMillis / 1000);
  if (out) *out = now;
  return now;
}
namespace uspmini {
MiniClient miniClient;
Alert MiniClient::alert() const { return Alert::Clear; }
Mains MiniClient::svitlobotMains() const { return Mains::Unknown; }
ShellyView MiniClient::shellyView() const { return ShellyView::Off; }
bool MiniClient::lanStepFits(uint32_t worstMs) const { return hostMillis + worstMs <= alertDue; }
}  // namespace uspmini

namespace {
/** The main loop for `ms`: alert checks on time, the history in between. */
void run(const Settings& settings, uint32_t ms) {
  const uint32_t end = hostMillis + ms;
  while (int32_t(end - hostMillis) > 0) {
    if (int32_t(hostMillis - alertDue) >= 0) {
      if (hostMillis - alertDue > alertLate) alertLate = hostMillis - alertDue;
      alertDue = hostMillis + kAlertEvery;
    }
    miniHistory.service(settings);
    hostMillis += 5;
  }
}

/** A new file system with two full files, the power off all the time. */
void fullHistory() {
  LittleFS = HostFs();
  constexpr uint32_t kAll = 2 * kEventFileBytes / sizeof(EventRecord);
  for (uint32_t i = 0; i < kAll; ++i) {
    EventRecord record = {kEpoch - 60 * (kAll - i), uint8_t(EventKind::Check), uint8_t(Mains::Off), 0, 0};
    record.check = eventCheck(record);
    saveEvents(LittleFS, &record, 1);
  }
}

void switchedOff(Settings& settings) {
  LittleFS.opens = 0;
  ESP.blockWalks = 0;
  run(settings, 60000);
  expect("switched off: no file is touched", LittleFS.opens == 0 && LittleFS.files.empty());
  expect("and the free memory is not walked through", ESP.blockWalks == 0);
}

void slowFiles(Settings& settings) {
  fullHistory();
  LittleFS.openMs = 90;   // as long as a step may take
  settings.clock.miniHistory = true;
  settings.clock.miniPowerLayout = uint8_t(PowerLayout::Stats);
  alertLate = 0;
  run(settings, 60000);
  expect("a slow file system: the totals of a full history are ready in a minute",
         miniHistory.stats().period.off > 1700);
  expect("and no alert check waited", alertLate <= 5);
  // The full file was put away, so the start is the first record of the new one.
  EventRecord first = {};
  readEvents(LittleFS, false, 0, reinterpret_cast<uint8_t*>(&first), sizeof first);
  expect("the history has the start and what it came after",
         first.kind == uint8_t(EventKind::Start) && first.detail == eventStart(RestartWhy::AfterCrash));
}

void layoutNotUsed(Settings& settings) {
  settings.clock.miniPowerLayout = uint8_t(PowerLayout::List);
  LittleFS.opens = 0;
  run(settings, 20 * 60000);
  expect("another layout: the history is not read", LittleFS.opens == 0);
  settings.clock.miniPowerLayout = uint8_t(PowerLayout::Stats);
}

void cleared() {
  alertDue = hostMillis;   // no step fits before the alert check
  const uint8_t shown = miniHistory.statsRevision();
  LittleFS.removesLeft = 0;
  expect("files that cannot be deleted: a failure, and the totals stay",
         !miniHistory.clear() && miniHistory.stats().period.known());
  LittleFS.removesLeft = SIZE_MAX;
  expect("deleted at the next try", miniHistory.clear());
  expect("a deleted history: the shown totals are gone before the next count",
         !miniHistory.stats().period.known() && miniHistory.statsRevision() != shown);
}

/** Runs until all records of two full files are in the totals. */
bool countedAll(const Settings& settings) {
  LittleFS.openMs = 0;
  for (int i = 0; i < 700 && miniHistory.stats().period.off < 4095; ++i) run(settings, 1000);
  return miniHistory.stats().period.off >= 4095;
}

/** The older file goes away, but nothing new is saved: the totals must follow. */
void lostRecords(Settings& settings) {
  run(settings, 20000);   // writes the first record after the deletion
  fullHistory();
  expect("two full files are counted", countedAll(settings));
  LittleFS.removesLeft = 1;
  expect("only one of two files is deleted: a failure", !miniHistory.clear() && LittleFS.files.size() == 1);
  run(settings, 5000);
  expect("and the totals have only the file that is left",
         miniHistory.stats().period.off >= 2047 && miniHistory.stats().period.off < 2200);

  fullHistory();
  expect("two full files are counted again", countedAll(settings));
  alertDue = hostMillis + kAlertEvery;
  LittleFS.opensLeft = 2;   // the end of the file is read, the file is put away, then nothing opens
  settings.clock.miniHistory = false;   // writes a stop
  miniHistory.service(settings);
  expect("a full file is put away and the new one does not open",
         LittleFS.files.size() == 1 && LittleFS.opensLeft == 0);
  LittleFS.opensLeft = SIZE_MAX;
  run(settings, 5000);   // the next try to write comes after a minute
  expect("the totals are counted again without the lost records",
         LittleFS.files.size() == 1 && miniHistory.stats().period.off >= 2047 &&
             miniHistory.stats().period.off < 2200);
  settings.clock.miniHistory = true;
}

void refusedWrites(const Settings& settings) {
  LittleFS = HostFs();
  LittleFS.openMs = 90;
  LittleFS.writeLimit = 0;
  alertLate = 0;
  run(settings, 60000);
  LittleFS.opens = 0;
  const unsigned before = miniHistory.failures();
  run(settings, 10 * 60000);
  const unsigned tries = miniHistory.failures() - before;
  expect("a flash that refuses writes is tried once a minute", tries >= 9 && tries <= 11);
  expect("and starts no count after each try", LittleFS.opens < 40);
  expect("and no alert check waited", alertLate <= 5);
  LittleFS.writeLimit = SIZE_MAX;
  run(settings, 2 * 60000);
  expect("then the waiting records are saved", LittleFS.files[USP_EVENT_FILE].size() > 0);
}

/** A loss of the Wi-Fi reaches the file, also after failed writes. */
void lostWifi(Settings& settings) {
  settings.clock.miniPowerLayout = uint8_t(PowerLayout::List);
  run(settings, 5000);
  const size_t before = LittleFS.files[USP_EVENT_FILE].size();
  wifiNow.down = true;
  wifiNow.downAt = hostMillis;
  wifiNow.downReason = 200;
  LittleFS.writeLimit = 0;
  alertLate = 0;
  run(settings, 90000);
  ++wifiNow.ended;
  wifiNow.at = wifiNow.downAt;
  wifiNow.ms = 90000;
  wifiNow.reason = 200;
  wifiNow.down = false;
  LittleFS.writeLimit = SIZE_MAX;
  run(settings, 2 * 60000);
  EventRecord records[2] = {};
  readEvents(LittleFS, false, uint32_t(before / sizeof(EventRecord)),
             reinterpret_cast<uint8_t*>(records), sizeof records);
  expect("a loss of the Wi-Fi during failed writes is in the file, with its length",
         records[0].kind == uint8_t(EventKind::WifiLost) && records[0].detail == 200 &&
             records[1].kind == uint8_t(EventKind::WifiBack) &&
             records[1].at - records[0].at == 90);
  expect("both once, and no alert check waited",
         LittleFS.files[USP_EVENT_FILE].size() == before + sizeof records && alertLate <= 5);
}

/** Without memory nothing is written; the record is saved later. */
void shortMemory(Settings& settings) {
  settings.clock.miniPowerLayout = uint8_t(PowerLayout::List);
  run(settings, 5000);
  ESP.blockWalks = 0;
  run(settings, 60000);
  expect("nothing to save: the free memory is not walked through", ESP.blockWalks == 0);
  const size_t before = LittleFS.files[USP_EVENT_FILE].size();
  ESP.maxFreeBlock = 4095;
  settings.clock.miniHistory = false;   // writes a stop
  run(settings, 30000);
  expect("no memory: the record waits", LittleFS.files[USP_EVENT_FILE].size() == before);
  ESP.maxFreeBlock = 4096;
  run(settings, 15000);
  expect("memory is back: it is saved, also with the history off",
         LittleFS.files[USP_EVENT_FILE].size() == before + sizeof(EventRecord));
}
}  // namespace

int main() {
  setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
  tzset();
  static Settings settings;
  switchedOff(settings);
  slowFiles(settings);
  layoutNotUsed(settings);
  cleared();
  lostRecords(settings);
  refusedWrites(settings);
  lostWifi(settings);
  shortMemory(settings);
  std::printf(failures ? "%d checks failed\n" : "All checks passed\n", failures);
  return failures ? 1 : 0;
}
