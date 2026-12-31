// MiniDiag.cpp: see MiniDiag.h.
#include "MiniDiag.h"
#if USP_MINI_DIAG_REPORTS
#include <Arduino.h>
#include <LittleFS.h>
#include <new>
#include <time.h>
#include "BuildId.h"
#include "BuildInfo.h"
#include "Clock.h"
#include "KeepAliveGuard.h"
#include "MiniClient.h"
#include "MiniRotation.h"
#include "Net.h"
#include "Platform.h"
#include "Settings.h"
#include "TxOrder.h"

extern RestartWhy appRestartWhy();   // why the panel started (main.cpp)

namespace uspmini {
MiniDiag miniDiag;

namespace {
#define USP_DIAG_STATE_FILE "/diag-state.bin"
#define USP_DIAG_HOURS_FILE "/diag-hours.bin"
// The longest time one step with files may take (see kWriteWorstMs in
// MiniHistory.cpp): a step writes two of them.
constexpr uint32_t kFilesWorstMs = 2000;
constexpr uint32_t kFilesRetryMs = 60000;   // after a step that failed
constexpr uint32_t kMinBlock = 4096;        // largest free piece a step needs
// Name of the board in the reports.
#if defined(ARDUINO_ARCH_ESP8266)
constexpr char kDiagModel[] = "ultra";
#else
constexpr char kDiagModel[] = FW_BOARD;
#endif

/** Read a whole file into `out`; the number of its bytes, 0 without one. */
size_t readFile(const char* name, void* out, size_t size) {
  File file = LittleFS.open(name, "r");
  if (!file) return 0;
  const int got = file.read(static_cast<uint8_t*>(out), size);
  file.close();
  return got > 0 ? size_t(got) : 0;
}

/** Replace a file. The old one stays until the new one is complete. */
bool writeFile(const char* name, const void* data, size_t size) {
  File file = LittleFS.open(name, "w");
  if (!file) return false;
  const bool ok = file.write(static_cast<const uint8_t*>(data), size) == size;
  file.close();
  return ok;
}

/** Bits of DiagData::on: only which features are used, not their settings. */
uint16_t featuresOn(const Settings& settings) {
  const ClockSettings& c = settings.clock;
  uint16_t on = 0;
  const auto add = [&on](DiagFeature feature, bool used) { if (used) on |= uint16_t(1u << feature); };
  add(DiagAlerts, c.miniAlertsOn);
  add(DiagMap, c.miniScreens & kAlertMapPageMask);
  add(DiagWeather, c.miniScreens & kWeatherPageMask);
  add(DiagWeather2, c.miniScreens & kWeather2PageMask);
  add(DiagAir, c.miniAirOn);
  add(DiagPower, miniClient.powerEnabled());
  add(DiagShelly, miniClient.shellyView() != ShellyView::Off);
  add(DiagCurrency, c.miniScreens & kCurrencyPageMask);
  add(DiagCrypto, c.miniScreens & kCryptoPageMask);
  add(DiagFuel, c.miniScreens & kFuelPageMask);
  add(DiagSports, c.miniScreens & kSportsPageMask);
  add(DiagSvitlobot, c.miniSvitlobotMode != 0);
  add(DiagMqtt, settings.mqtt.enabled);
#if USP_MINI_ALERT_RELAY
  add(DiagRelay, settings.alertRelay.get() && settings.alertRelay.get()->enabled);
#endif
#if USP_MINI_AIDA64
  add(DiagAida64, settings.aida64.enabled);
#endif
  add(DiagHistory, c.miniHistory);
  return on;
}

void readCounters(DiagCounters& out) {
  out.drops = netWifiLosses().ended;
#if defined(ARDUINO_ARCH_ESP8266)
  out.reordered = txorder::reordered();
  out.lost = txorder::lostEnds();
  out.skips = keepalive::skipped();
#endif
  out.checks = miniClient.alertChecks();
  out.good = miniClient.alertSuccess().count;
  out.memory = miniClient.alertMemorySkips();
  for (uint8_t i = 0; i < kSourceCount; ++i) out.fails[i] = miniClient.sourceFails().of(Source(i));
  for (uint8_t i = 0; i < kFailStepCount; ++i) out.steps[i] = MiniClient::failSteps().of(FailStep(i));
}

uint32_t lowestHeap() {
  uint32_t heap, block;
  platformLows(heap, block);
  return heap == UINT32_MAX ? platformFreeHeap() : heap;   // no sample yet
}

/** Memory of one report while it is made: more than the stack has. */
struct Work {
  DiagData data;
  char text[kDiagReportMax + 1];
};
}  // namespace

void MiniDiag::newNumber() {
  state_ = DiagState{};
  state_.magic = kDiagMagic;
  uint32_t random[8];
  for (uint32_t& word : random) word = platformRandom();
  memcpy(state_.id, random, sizeof state_.id);
  memcpy(state_.key, random + 4, sizeof state_.key);
}

bool MiniDiag::saveState() { return writeFile(USP_DIAG_STATE_FILE, &state_, sizeof state_); }

void MiniDiag::begin(bool crashed) {
  if (!settingsMounted()) return;   // rescue mode: the files are left alone
  if (readFile(USP_DIAG_STATE_FILE, &state_, sizeof state_) != sizeof state_ || state_.magic != kDiagMagic)
    newNumber();
  if (state_.waiting == kDiagUntried) timer_.holdOff();
  ++state_.boot;
  if (state_.starts < UINT16_MAX) ++state_.starts;
  if (crashed && state_.crashes < UINT16_MAX) ++state_.crashes;
  // Without the new number of the start in flash two starts could send
  // different reports under one number.
  ready_ = saveState();
}

void MiniDiag::collect(const Settings& settings, DiagData& out) {
  out.state = state_;
  out.n = reports_ + 1;
  out.up = platformUptimeSec();
  out.sec = out.up - madeSec_;
  out.start = appRestartWhy();
  out.free = platformFreeHeap();
  out.low = lowestHeap();
  out.block = platformMaxFreeBlock();
  out.stack = platformFreeContStack();
  out.rssi = netRSSI();
  out.channel = uint8_t(WiFi.channel());
  out.reason = netWifiLosses().reason;
  out.longestSec = netLongestLossMs() / 1000;
  out.lateMs = miniClient.alertLateMaxMs();
  out.on = featuresOn(settings);
  out.before = before_;
  readCounters(out.now);
  out.crashed = state_.crashes && platformCrashRecordGet(out.crash);
  out.epoch = uint32_t(time(nullptr));
  out.hourCount = uint8_t(readFile(USP_DIAG_HOURS_FILE, out.hours, sizeof out.hours) / sizeof(DiagHour));
  out.lines = netLogCount();
  out.line = netLogText;
}

bool MiniDiag::makeReport(const Settings& settings, uint32_t now) {
  const std::unique_ptr<Work> work(new (std::nothrow) Work);
  if (!work) return false;
  collect(settings, work->data);
  const size_t size = writeDiagReport(work->data, kDiagModel, FW_VERSION_FULL, buildCommit(),
                                      work->text, sizeof work->text);
  if (!size || !writeFile(USP_DIAG_REPORT_FILE, work->text, size)) return false;
  const DiagState old = state_;
  state_.waiting = kDiagUntried;
  state_.madeAt = work->data.epoch;
  state_.starts = state_.crashes = 0;
  if (!saveState()) {
    state_ = old;
    return false;
  }
  LittleFS.remove(USP_DIAG_HOURS_FILE);
  before_ = work->data.now;
  madeSec_ = work->data.up;
  ++reports_;
  timer_.made(now);
  return true;
}

void MiniDiag::noteHour(uint32_t now) {
  DiagHour hours[kDiagHours];
  size_t count = readFile(USP_DIAG_HOURS_FILE, hours, sizeof hours) / sizeof hours[0];
  if (count == kDiagHours) memmove(hours, hours + 1, sizeof hours - sizeof hours[0]);
  else ++count;
  const uint32_t drops = netWifiLosses().ended, more = drops - hourDrops_, low = lowestHeap();
  DiagHour& hour = hours[count - 1];
  hour.at = uint32_t(time(nullptr));
  hour.low = uint16_t(low < 65535 ? low : 65535);
  hour.drops = uint8_t(more < 255 ? more : 255);
  hour.starts = !laterHour_;
  writeFile(USP_DIAG_HOURS_FILE, hours, count * sizeof hours[0]);
  hourAt_ = now;
  hourDrops_ = drops;
  laterHour_ = true;
}

void MiniDiag::service(const Settings& settings) {
  const uint32_t now = millis();
  if (!ready_ || forget_ || !clockSynced()) return;
  const bool hourOver = now - hourAt_ >= kDiagHourMs;
  if (!hourOver && !timer_.makeDue(now, state_.waiting)) return;
  if (tried_ && now - triedAt_ < kFilesRetryMs) return;
  if (!miniClient.lanStepFits(kFilesWorstMs) || platformMaxFreeBlock() < kMinBlock) return;
  tried_ = true;
  triedAt_ = now;
  if (hourOver) {
    noteHour(now);
    return;
  }
  makeReport(settings, now);
}

MiniDiag::Job MiniDiag::job(uint32_t now) const {
  if (!ready_ || (!forget_ && !state_.waiting) || !timer_.sendDue(now)) return Job::None;
  return forget_ ? Job::Forget : Job::Report;
}

void MiniDiag::finished(Job job, int status, uint32_t now) {
  status_ = status;
  const DiagAnswer answer = diagAnswer(status);
  timer_.answered(now, answer);
  const uint32_t epoch = uint32_t(time(nullptr));
  const bool old = job == Job::Report && epoch > state_.madeAt && epoch - state_.madeAt > kDiagKeepSec;
  if (answer == DiagAnswer::Later && !old) {
    if (state_.waiting != kDiagUntried) return;
    state_.waiting = kDiagTried;
    saveState();
    return;
  }
  if (job == Job::Forget) {
    forget_ = false;
    if (answer != DiagAnswer::Taken) return;
    // The next reports come under a new number, so the deleted one stays gone.
    clear();
    ready_ = true;
    newNumber();
    state_.boot = 1;
    timer_.made(now);   // the next report in 15 minutes
  } else {
    state_.waiting = kDiagNone;
    if (answer == DiagAnswer::Taken) {
      taken_ = true;
      takenAt_ = hourAt_ = now;
      hourDrops_ = netWifiLosses().ended;
      laterHour_ = true;
    }
  }
  saveState();
}

void MiniDiag::askForget() {
  forget_ = ready_;
  timer_.hurry();
}

bool MiniDiag::clear() {
  ready_ = false;   // nothing is made or sent any more
  bool gone = true;
  for (const char* name : {USP_DIAG_STATE_FILE, USP_DIAG_REPORT_FILE, USP_DIAG_HOURS_FILE})
    if (LittleFS.exists(name) && !LittleFS.remove(name)) gone = false;
  return gone;
}
}  // namespace uspmini
#endif  // USP_MINI_DIAG_REPORTS
