// Timing rules for joining Wi-Fi (src/MiniWifiRetryPolicy.h): the time limit
// of an attempt, the one extra wait for an address, and the pauses between
// setup-mode attempts.
#include <cassert>
#include <cstdio>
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

int main() {
  attemptAndGrace();
  pausesGrow();
  refusedNetworkWaitsLong();
  attemptKeepsPause();
  timerWrap();
  std::puts("Wi-Fi retry policy: PASS");
}
