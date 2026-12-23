// Timing rules for joining Wi-Fi (src/MiniWifiRetryPolicy.h): the time limit
// of an attempt, the one extra wait for an address, and the pauses between
// setup-mode attempts.
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "MiniWifiRetryPolicy.h"

using uspmini::WifiRetryPolicy;

// An attempt ends exactly at its budget and gets the extra wait only once,
// and only when the panel is associated.
static void attemptAndGrace() {
  WifiRetryPolicy p;
  p.start(100, 12000);
  assert(!p.expired(12099));
  assert(p.expired(12100));
  assert(!p.extendDhcp(12099, true));    // not out of time yet
  assert(!p.extendDhcp(12100, false));   // not associated: no extra wait
  assert(p.extendDhcp(12100, true));
  assert(!p.expired(12100 + WifiRetryPolicy::kDhcpGraceMs - 1));
  assert(p.expired(12100 + WifiRetryPolicy::kDhcpGraceMs));
  assert(!p.extendDhcp(12100 + WifiRetryPolicy::kDhcpGraceMs, true));   // once only
  p.start(50000, 10);                    // a new attempt may get it again
  assert(p.extendDhcp(50010, true));
}

// Pauses for a network that was not found: 15, 30, 60, 90, 90 seconds.
static void pausesGrow() {
  WifiRetryPolicy p;
  const uint32_t want[] = {15000, 30000, 60000, 90000, 90000, 90000};
  uint32_t now = 1000;
  for (uint32_t pause : want) {
    p.retryLater(now, true);
    assert(!p.expired(now + pause - 1));
    assert(p.expired(now + pause));
    now += pause;
  }
}

// A network that was found and refused the panel gets the long pause at
// once, and the pauses stay long afterwards.
static void refusedNetworkWaitsLong() {
  WifiRetryPolicy p;
  p.retryLater(0, false);
  assert(!p.expired(WifiRetryPolicy::kMaxPauseMs - 1));
  assert(p.expired(WifiRetryPolicy::kMaxPauseMs));
  p.retryLater(100000, true);
  assert(!p.expired(100000 + WifiRetryPolicy::kMaxPauseMs - 1));
  assert(p.expired(100000 + WifiRetryPolicy::kMaxPauseMs));
}

// An attempt between two pauses does not reset the growth of the pauses.
static void attemptKeepsPause() {
  WifiRetryPolicy p;
  p.retryLater(0, true);        // 15 s
  p.start(15000, 8000);         // the attempt itself
  p.retryLater(23000, true);    // 30 s
  assert(!p.expired(52999));
  assert(p.expired(53000));
}

// All of it also holds when millis() wraps around.
static void timerWrap() {
  WifiRetryPolicy p;
  p.start(0xfffffff0u, 32);
  assert(!p.expired(15));
  assert(p.expired(16));
  assert(p.extendDhcp(16, true));
  p.retryLater(0xffffff00u, true);
  assert(!p.expired(0xffffff00u + 14999));
  assert(p.expired(0xffffff00u + 15000));
}

// --- Setup mode as a whole (SetupRetry) ------------------------------------

using uspmini::SetupRetry;
using uspmini::SetupStep;
using uspmini::kWifiJoinBudgetMs;
using uspmini::kWifiUnseenBudgetMs;

// Step once a second from `from` until something other than None comes
// back or `limit` is reached; `now` is left at the time of that step.
static SetupStep runUntil(SetupRetry& r, uint32_t& now, uint32_t limit,
                          bool busy = false, bool connected = false,
                          bool associated = false) {
  for (; now <= limit; now += 1000) {
    const SetupStep step = r.step(now, busy, connected, associated);
    if (step != SetupStep::None) return step;
  }
  return SetupStep::None;
}

// One saved network that was not in the air at start-up (router still
// starting): tries begin 15, 30, 60, 90, 90 s after the previous one ended,
// each with the long limit a single network always has.
static void singleNetworkAfterPowerCut() {
  SetupRetry r;
  r.begin(0, 1, 0b0, 0b1);
  uint32_t now = 0, ended = 0;
  for (uint32_t pause : {15000u, 30000u, 60000u, 90000u, 90000u}) {
    assert(runUntil(r, now, ended + 200000) == SetupStep::Join);
    assert(now == ended + pause && r.network() == 0);
    assert(runUntil(r, now, now + 200000) == SetupStep::Fail);
    assert(now == ended + pause + kWifiJoinBudgetMs && r.network() == 0);
    ended = now;
  }
}

// A network that was in the air and refused the panel: first try only
// after the long pause, so the hotspot is left alone meanwhile.
static void refusedNetworkLeavesHotspotAlone() {
  SetupRetry r;
  r.begin(0, 1, 0b1, 0b1);
  uint32_t now = 0;
  assert(runUntil(r, now, 300000) == SetupStep::Join);
  assert(now == 90000);
}

// Two networks: 0 was not found (short limit), 1 was found (long limit).
// They are tried in turn; once the found one is next, pauses are long.
static void mixedNetworks() {
  SetupRetry r;
  r.begin(0, 2, 0b10, 0b10);
  uint32_t now = 0;
  assert(runUntil(r, now, 300000) == SetupStep::Join);
  assert(now == 15000 && r.network() == 0);
  assert(runUntil(r, now, 300000) == SetupStep::Fail);
  assert(now == 15000 + kWifiUnseenBudgetMs && r.network() == 0);
  uint32_t ended = now;
  assert(runUntil(r, now, 600000) == SetupStep::Join);
  assert(now == ended + 90000 && r.network() == 1);
  assert(runUntil(r, now, 600000) == SetupStep::Fail);
  assert(now == ended + 90000 + kWifiJoinBudgetMs && r.network() == 1);
  ended = now;
  assert(runUntil(r, now, 900000) == SetupStep::Join);
  assert(now == ended + 90000 && r.network() == 0);   // stays long from here on
}

// The router accepted the panel but the address is late: one extra wait,
// then the join either succeeds (restart) or fails after exactly the same
// total time the boot join allows (limit + extra wait). Equal limits keep
// a join that worked here from failing again after the restart.
static void lateAddress() {
  SetupRetry r;
  r.begin(0, 1, 0b0, 0b1);
  uint32_t now = 0;
  assert(runUntil(r, now, 100000) == SetupStep::Join);
  const uint32_t started = now;
  assert(runUntil(r, now, started + 200000, false, false, true) == SetupStep::Fail);
  assert(now == started + kWifiJoinBudgetMs + WifiRetryPolicy::kDhcpGraceMs);

  SetupRetry ok;
  ok.begin(0, 1, 0b0, 0b1);
  now = 0;
  assert(runUntil(ok, now, 100000) == SetupStep::Join);
  now += kWifiJoinBudgetMs;                         // out of time, associated
  assert(ok.step(now, false, false, true) == SetupStep::None);
  assert(ok.step(now + 5000, false, true, true) == SetupStep::Restart);
}

// The association flag counts only at the moment the attempt runs out of
// time. Associated earlier and dropped again: no extra wait.
static void staleAssociationGivesNoExtraWait() {
  SetupRetry r;
  r.begin(0, 1, 0b0, 0b1);
  uint32_t now = 0;
  assert(runUntil(r, now, 100000) == SetupStep::Join);
  const uint32_t started = now;
  assert(r.step(started + 1000, false, false, true) == SetupStep::None);
  now = started + 2000;
  assert(runUntil(r, now, started + 200000) == SetupStep::Fail);
  assert(now == started + kWifiJoinBudgetMs);
}

// A phone joins the hotspot: a running attempt is dropped at once, also
// during the extra wait, without a failure note; no attempt starts while
// the phone is there; a finished join still restarts the panel.
static void hotspotClient() {
  SetupRetry r;
  r.begin(0, 1, 0b0, 0b1);
  uint32_t now = 0;
  assert(runUntil(r, now, 100000) == SetupStep::Join);
  assert(r.step(now + 1000, true, false, false) == SetupStep::Abort);
  now += 2000;
  assert(runUntil(r, now, now + 600000, true) == SetupStep::None);   // phone stays
  assert(runUntil(r, now, now + 1000) == SetupStep::Join);           // phone left

  const uint32_t started = now;
  assert(r.step(started + kWifiJoinBudgetMs, false, false, true) == SetupStep::None);
  assert(r.step(started + kWifiJoinBudgetMs + 1000, true, false, true) == SetupStep::Abort);

  now = started + kWifiJoinBudgetMs + 2000;
  assert(runUntil(r, now, now + 200000) == SetupStep::Join);
  assert(r.step(now + 1000, true, true, true) == SetupStep::Restart);
}

// No saved networks: nothing ever happens.
static void noNetworks() {
  SetupRetry r;
  r.begin(0, 0, 0, 0);
  uint32_t now = 0;
  assert(runUntil(r, now, 600000) == SetupStep::None);
}

int main() {
  attemptAndGrace();
  pausesGrow();
  refusedNetworkWaitsLong();
  attemptKeepsPause();
  timerWrap();
  singleNetworkAfterPowerCut();
  refusedNetworkLeavesHotspotAlone();
  mixedNetworks();
  lateAddress();
  staleAssociationGivesNoExtraWait();
  hotspotClient();
  noNetworks();
  std::puts("Wi-Fi retry policy: PASS");
}
