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
#include "RestartWhy.h"
#include "Settings.h"

extern RestartWhy appRestartWhy();   // why the panel started (main.cpp)

namespace uspmini {
MiniHistory miniHistory;

namespace {
// The longest time one write may take: the flash chip needs up to 0.4 s to
// erase a block, and a write can need two. A write starts only when it
// surely ends before the next alert check.
constexpr uint32_t kWriteWorstMs = 1000;
// After a failed write the next try comes a minute later.
constexpr uint32_t kRetryMs = 60000;
// One step of the totals: a file is opened and 512 bytes are read, a few
// milliseconds. The rest is reserve for a slow or worn flash chip.
constexpr uint32_t kCountWorstMs = 100;
// Opening a file needs a little memory; alert checks need it more.
constexpr uint32_t kMinBlock = 4096;

// Asked last, only when a file is about to be opened: finding the largest
// free piece takes the Ultra a walk through its whole memory.
bool memoryFits() { return platformMaxFreeBlock() >= kMinBlock; }

// What this start came after.
EventStart startReason() {
  switch (appRestartWhy()) {
    case RestartWhy::Power:
    case RestartWhy::LowPower:   return EventStart::PowerOn;
    case RestartWhy::Crash:
    case RestartWhy::Frozen:
    case RestartWhy::AfterCrash: return EventStart::Fault;
    default:                     return EventStart::Restart;
  }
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
  const bool retryLater = failed_ && uint32_t(millis() - failedAt_) < kRetryMs;
  if (log_.waitingCount() && !retryLater) {
    if (miniClient.lanStepFits(kWriteWorstMs) && memoryFits()) save();
    return;
  }
#if USP_MINI_POWER_STATS
  if (settings.clock.miniPowerLayout == uint8_t(PowerLayout::Stats) && clockTrusted() &&
      miniClient.lanStepFits(kCountWorstMs) && memoryFits())
    stats_.step(LittleFS, uint32_t(time(nullptr)));
#endif
}

#if USP_MINI_POWER_STATS
const PowerStats& MiniHistory::stats() const { return stats_.totals(); }
uint8_t MiniHistory::statsRevision() const { return stats_.revision(); }
#endif

void MiniHistory::save() {
  bool moved = false;
  const uint8_t saved = saveEvents(LittleFS, log_.waiting(), log_.waitingCount(), &moved);
  log_.saved(saved);
#if USP_MINI_POWER_STATS
  if (saved || moved) stats_.changed();
  else stats_.interrupt();
#endif
  failed_ = log_.waitingCount() > 0;
  if (!failed_) return;
  failedAt_ = millis();
  if (failures_ < UINT16_MAX) ++failures_;
}

void MiniHistory::beforeRestart() {
  if (!on_) return;
  log_.stop(epochNow());
  if (log_.waitingCount()) save();
}

size_t MiniHistory::read(bool old, uint32_t from, uint8_t* out, size_t size) const {
  return readEvents(LittleFS, old, from, out, size);
}

bool MiniHistory::clear() {
  log_.clear();
  const bool gone = deleteEvents(LittleFS);
#if USP_MINI_POWER_STATS
  if (gone) stats_.clear();
  else stats_.changed();   // the totals show what is still there
#endif
  return gone;
}
}  // namespace uspmini
#endif  // USP_MINI_HISTORY
