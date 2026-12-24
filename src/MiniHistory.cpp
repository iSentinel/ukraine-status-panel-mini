// MiniHistory.cpp: see MiniHistory.h.
#include "MiniHistory.h"
#if USP_MINI_HISTORY
#include <Arduino.h>
#include <LittleFS.h>
#include <time.h>
#include "Clock.h"
#include "MiniClient.h"
#include "MiniPowerLayout.h"
#include "Platform.h"
#include "Settings.h"

namespace uspmini {
MiniHistory miniHistory;

namespace {
// The longest time one write may take: the flash chip needs up to 0.4 s to
// erase a block, and a write can need two. A write starts only when it
// surely ends before the next alert check.
constexpr uint32_t kWriteWorstMs = 1000;
// After a failed write the next try comes a minute later.
constexpr uint32_t kRetryMs = 60000;
// Reading the whole history (32 KB) and counting it, with a large reserve.
constexpr uint32_t kCountWorstMs = 500;
// The totals are counted again after a new record and at least this often.
constexpr uint32_t kCountMs = 600000;
// Opening a file needs a little memory; alert checks need it more.
constexpr uint32_t kMinBlock = 4096;

// What this start came after.
EventStart startReason() {
  if (platformRestartedAfterFault()) return EventStart::Fault;
  return platformPoweredOn() ? EventStart::PowerOn : EventStart::Restart;
}

// The mains as the panel knows them. The Shelly or the pinged device of the
// SvitloBot settings comes first: its state already waits out short pauses
// (MainsWatch). Then a Shelly that only the screens use. Last, a panel that
// reports itself to SvitloBot has power as long as it runs.
void readMains(const Settings& settings, EventState& out) {
#if USP_MINI_POWER
  const SvitlobotMode mode = miniClient.svitlobotMode();
  if (mode == SvitlobotMode::Shelly || mode == SvitlobotMode::Host) {
    out.mains = miniClient.svitlobotMains();
    out.source = mode == SvitlobotMode::Host ? MainsSource::Ping : MainsSource::Shelly;
    return;
  }
#endif
#if USP_MINI_SHELLY
  if (miniClient.shellyView() != ShellyView::Off) {
    out.source = MainsSource::Shelly;
    if (miniClient.shellyView() != ShellyView::Reported) return;
    const ShellyStatus& meter = miniClient.shelly();
    const float volts = meter.volts[meter.count == 3 ? settings.clock.miniShellyPhase : 0];
    out.mains = volts >= kMainsMinVolts ? Mains::On : Mains::Off;
    return;
  }
#endif
#if USP_MINI_POWER
  if (mode == SvitlobotMode::Panel) out = {Mains::On, out.alert, MainsSource::Panel};
#endif
  (void)settings;
}

// The state now. An old alert answer says nothing about this moment, and
// with alerts switched off nothing is known about them.
EventState stateNow(const Settings& settings) {
  EventState state;
  if (miniClient.alertsEnabled()) {
    const Alert alert = miniClient.alert();
    if (alert != Alert::StaleActive) state.alert = alert;
  }
  readMains(settings, state);
  return state;
}

// Unix time, or 0 while the clock is not sure.
uint32_t epochNow() { return clockTrusted() ? uint32_t(time(nullptr)) : 0; }
}  // namespace

void MiniHistory::service(const Settings& settings) {
  const bool on = settings.clock.miniHistory;
  if (on) log_.note(millis(), epochNow(), stateNow(settings), startReason());
  else if (on_) log_.stop(epochNow());
  on_ = on;
  if (platformMaxFreeBlock() < kMinBlock) return;
  const bool retryLater = failed_ && uint32_t(millis() - failedAt_) < kRetryMs;
  if (log_.waitingCount() && !retryLater) {
    if (miniClient.lanStepFits(kWriteWorstMs)) save();
    return;
  }
#if USP_MINI_POWER_STATS
  if (settings.clock.miniPowerLayout == uint8_t(PowerLayout::Stats) && clockTrusted() &&
      (!statsReady_ || uint32_t(millis() - statsAt_) >= kCountMs) &&
      miniClient.lanStepFits(kCountWorstMs))
    countStats();
#endif
}

#if USP_MINI_POWER_STATS
const PowerStats& MiniHistory::stats() const { return stats_; }

void MiniHistory::countStats() {
  StatsCounter counter(statsBounds(time(nullptr)));
  forEachEvent(LittleFS, [&counter](const EventRecord& record) { counter.add(record); });
  stats_ = counter.finish();
  statsAt_ = millis();
  statsReady_ = true;
}
#endif

void MiniHistory::save() {
  failed_ = !saveEvents(LittleFS, log_.waiting(), log_.waitingCount());
  if (failed_) {
    failedAt_ = millis();
    if (failures_ < UINT16_MAX) ++failures_;
    return;
  }
  log_.saved();
#if USP_MINI_POWER_STATS
  statsReady_ = false;
#endif
}

void MiniHistory::beforeRestart() {
  if (!on_) return;
  log_.stop(epochNow());
  if (log_.waitingCount()) save();
}

size_t MiniHistory::read(bool old, uint32_t from, uint8_t* out, size_t size) const {
  return readEvents(LittleFS, old, from, out, size);
}

void MiniHistory::clear() {
  log_.clear();
  deleteEvents(LittleFS);
#if USP_MINI_POWER_STATS
  statsReady_ = false;
#endif
}
}  // namespace uspmini
#endif  // USP_MINI_HISTORY
