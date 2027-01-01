// Timing rules for joining Wi-Fi (src/MiniWifiRetryPolicy.h): the time limit
// of an attempt, the one extra wait for an address, the pauses between
// setup-mode attempts, and the new joins after a drop in normal operation.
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

// The first pause is short, every later one 30 seconds.
static void pausesStayShort() {
  WifiRetryPolicy p;
  const uint32_t want[] = {15000, 30000, 30000, 30000};
  uint32_t now = 1000;
  for (uint32_t pause : want) {
    p.retryLater(now);
    assert(!p.expired(now + pause - 1));
    assert(p.expired(now + pause));
    now += pause;
    p.start(now, 8000);   // the attempt itself does not change the pauses
    now += 8000;
  }
}

// All of it also holds when millis() wraps around.
static void timerWrap() {
  WifiRetryPolicy p;
  p.start(0xfffffff0u, 32);
  assert(!p.expired(15));
  assert(p.expired(16));
  assert(p.extendDhcp(16, true));
  p.retryLater(0xffffff00u);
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

// One saved network that keeps refusing the panel: tries begin 15, 30, 30 s
// after the previous one ended, each with the long limit a single network
// always has.
static void singleNetworkKeepsTrying() {
  SetupRetry r;
  r.begin(0, 1, 0b1);
  uint32_t now = 0, ended = 0;
  for (uint32_t pause : {15000u, 30000u, 30000u, 30000u}) {
    assert(runUntil(r, now, ended + 200000) == SetupStep::Join);
    assert(now == ended + pause && r.network() == 0);
    assert(runUntil(r, now, now + 200000) == SetupStep::Fail);
    assert(now == ended + pause + kWifiJoinBudgetMs && r.network() == 0);
    ended = now;
  }
}

// Runs setup mode with `count` saved networks (bit i of `longJoin`: network
// i gets the long limit). Network 0 works again from `worksAt` on and then
// gives an address `addressMs` after the start of an attempt; the others
// never work. Nobody is on the hotspot. Returns when the panel restarts.
static uint32_t restartTime(uint8_t count, uint8_t longJoin, uint32_t worksAt,
                            uint32_t addressMs) {
  SetupRetry r;
  r.begin(0, count, longJoin);
  bool good = false;      // the running attempt began while network 0 worked
  uint32_t started = 0;   // when it began
  for (uint32_t now = 0;; now += 1000) {
    const bool connected = good && now - started >= addressMs;
    const SetupStep step = r.step(now, false, connected, good);
    if (step == SetupStep::Restart) return now;
    if (step == SetupStep::Join) {
      started = now;
      good = r.network() == 0 && now >= worksAt;
    }
    assert(now < 2000000);
  }
}

// The longest time from the moment the network works again to the restart,
// for every second of ten minutes at which that may happen.
static uint32_t longestWait(uint8_t count, uint8_t longJoin, uint32_t addressMs) {
  uint32_t longest = 0;
  for (uint32_t worksAt = 0; worksAt < 600000; worksAt += 1000) {
    const uint32_t wait = restartTime(count, longJoin, worksAt, addressMs) - worksAt;
    if (wait > longest) longest = wait;
  }
  return longest;
}

// Issue 42: how long the panel stays in setup mode after the network works
// again, when the next attempt joins. The start after it and the first
// alert check come on top; they are measured on a panel, not here.
static void backSoonAfterRefusals() {
  // One network: a failed attempt (30 s), a pause (30 s), the join (1 s).
  assert(longestWait(1, 0b1, 1000) <= 61000);
  // The address comes 45 s after the start of the join: later by that time.
  assert(longestWait(1, 0b1, 45000) <= 105000);
  // Two and three networks that the boot scan has found: the others are
  // tried in between, each for 30 s and with its own pause of 30 s.
  assert(longestWait(2, 0b11, 1000) <= 121000);
  assert(longestWait(3, 0b111, 1000) <= 181000);
  // Others that the scan has not found cost only 8 s each.
  assert(longestWait(3, 0b001, 1000) <= 137000);
}

// Two networks: 0 was not found by the boot scan (short limit), 1 was found
// (long limit). They are tried in turn with the same pauses.
static void mixedNetworks() {
  SetupRetry r;
  r.begin(0, 2, 0b10);
  uint32_t now = 0, ended = 0;
  const uint32_t pauses[] = {15000, 30000, 30000, 30000};
  for (uint8_t i = 0; i < 4; i++) {
    const uint32_t limit = i % 2 ? kWifiJoinBudgetMs : kWifiUnseenBudgetMs;
    assert(runUntil(r, now, ended + 200000) == SetupStep::Join);
    assert(now == ended + pauses[i] && r.network() == i % 2);
    assert(runUntil(r, now, now + 200000) == SetupStep::Fail);
    assert(now == ended + pauses[i] + limit && r.network() == i % 2);
    ended = now;
  }
}

// The router accepted the panel but the address is late: one extra wait,
// then the join either succeeds (restart) or fails after exactly the same
// total time the boot join allows (limit + extra wait). Equal limits keep
// a join that worked here from failing again after the restart.
static void lateAddress() {
  SetupRetry r;
  r.begin(0, 1, 0b1);
  uint32_t now = 0;
  assert(runUntil(r, now, 100000) == SetupStep::Join);
  const uint32_t started = now;
  assert(runUntil(r, now, started + 200000, false, false, true) == SetupStep::Fail);
  assert(now == started + kWifiJoinBudgetMs + WifiRetryPolicy::kDhcpGraceMs);

  SetupRetry ok;
  ok.begin(0, 1, 0b1);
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
  r.begin(0, 1, 0b1);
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
  r.begin(0, 1, 0b1);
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

// --- Who on the hotspot holds the tries back (hotspotInUse) ---------------

using uspmini::hotspotInUse;
using uspmini::kHotspotUseHoldMs;

// Setup mode with one saved network that never works, run once a second
// from `from` to `to`. `clients`: devices on the hotspot. `usedAt(now)`:
// the last use of the settings page as webPortalUsedAt() would give it.
// Counts the tries that start and the ones stopped for a person.
struct HotspotRun {
  unsigned joins = 0, aborts = 0;
  uint32_t firstJoin = 0;
  uint32_t lastAbort = 0;
  uint32_t joinAfterAbort = 0;   // first try after the last stop, 0 = none
};
template <class UsedAt>
static HotspotRun runHotspot(uint32_t from, uint32_t to, uint8_t clients,
                             UsedAt usedAt) {
  SetupRetry r;
  r.begin(from, 1, 0b1);
  HotspotRun run;
  for (uint32_t now = from; now != to; now += 1000) {
    const bool busy = hotspotInUse(now, clients, usedAt(now));
    const SetupStep step = r.step(now, busy, false, false);
    if (step == SetupStep::Join) {
      if (run.joins++ == 0) run.firstJoin = now;
      if (run.aborts && !run.joinAfterAbort) run.joinAfterAbort = now;
    }
    if (step == SetupStep::Abort) {
      run.aborts++;
      run.lastAbort = now;
      run.joinAfterAbort = 0;
    }
  }
  return run;
}

// A phone that joined the hotspot by itself and never opened the page
// does not stop the tries: one a minute, the first after 15 s.
static void phoneOnHotspotDoesNotHold() {
  const HotspotRun run = runHotspot(0, 600000, 1, [](uint32_t) { return 0u; });
  assert(run.firstJoin == 15000 && run.joins >= 9 && run.aborts == 0);
}

// A page that was opened once and then forgotten only asks for the status,
// which does not count as use: the tries wait 5 minutes, then go on.
static void forgottenPageHoldsFiveMinutes() {
  const uint32_t opened = 10000;
  const HotspotRun run = runHotspot(0, 1200000, 1, [=](uint32_t now) {
    return now >= opened ? opened : 0u;
  });
  // The first try (at 15 s) waits for the end of the 5 minutes.
  assert(run.firstJoin == opened + kHotspotUseHoldMs);
  assert(run.joins >= 14 && run.aborts == 0);
}

// A person opens the page at 20 s, looks for networks at 80 s and is
// still typing the password at 3 min: no try starts, none is stopped,
// and 5 minutes after the last action the tries go on.
static void personTypingIsNotDisturbed() {
  const HotspotRun run = runHotspot(0, 900000, 1, [](uint32_t now) {
    return now >= 80000 ? 80000u : now >= 20000 ? 20000u : 0u;
  });
  // The try that had started at 15 s, before the person came, stops at
  // 20 s so that the person keeps the hotspot. The next one starts only
  // 5 minutes after the last action (80 s).
  assert(run.firstJoin == 15000 && run.aborts == 1 && run.lastAbort == 20000);
  assert(run.joinAfterAbort == 80000 + kHotspotUseHoldMs);
}

// Only devices on the hotspot count, and millis() may wrap around.
static void hotspotUseRules() {
  assert(!hotspotInUse(1000, 0, 500));               // page used over the home network
  assert(hotspotInUse(1000, 1, 500));
  assert(!hotspotInUse(500 + kHotspotUseHoldMs, 1, 500));
  assert(hotspotInUse(100, 2, 0xFFFFFF00u));          // used just before the wrap
}

// No saved networks: nothing ever happens.
static void noNetworks() {
  SetupRetry r;
  r.begin(0, 0, 0);
  uint32_t now = 0;
  assert(runUntil(r, now, 600000) == SetupStep::None);
}

// --- Normal operation after a drop (LinkRetry) -----------------------------

using uspmini::LinkRetry;
using uspmini::LinkStep;

// A panel that lost its connection at `start`, stepped 10 times a second.
template <class Retry>
struct DropOf {
  Retry link;
  uint32_t start;
  uint32_t passed = 0;   // time since the drop
  uint8_t networks;
  explicit DropOf(uint8_t count = 1, uint32_t from = 1000) : start(from), networks(count) {
    assert(link.step(start - 100, true, true, networks) == LinkStep::None);
  }
  // The first join until `limit` after the drop; None when there is none.
  LinkStep until(uint32_t limit, bool associated = false) {
    for (; passed < limit; passed += 100) {
      const LinkStep step = link.step(start + passed, false, associated, networks);
      if (step != LinkStep::None) return step;
    }
    return LinkStep::None;
  }
  // The next step is `want`, exactly `at` after the drop.
  void expect(LinkStep want, uint32_t at, bool associated = false) {
    assert(until(at + 1, associated) == want);
    assert(passed == at);
    passed += 100;
  }
};

using Drop = DropOf<LinkRetry>;
using SteadyDrop = DropOf<uspmini::SteadyLinkRetry>;

// One network whose router is off: the pauses grow to 30 s and stay there.
// Also when millis() wraps around in the middle.
static void routerOff() {
  for (uint32_t from : {1000u, 0xffffffffu - 20000u}) {
    Drop drop(1, from);
    for (uint32_t at : {10000u, 30000u, 60000u, 90000u, 120000u})
      drop.expect(LinkStep::Again, at);
  }
}

// ESP32: the pauses stay at 10 s, also across millis() wrap. The next saved
// network still gets its turn after 45 s, and a join that waits for its
// address is still left alone for 30 s.
static void steadyPauses() {
  for (uint32_t from : {1000u, 0xffffffffu - 20000u}) {
    SteadyDrop drop(1, from);
    for (uint32_t at = 10000; at <= 180000; at += 10000) drop.expect(LinkStep::Again, at);
  }
  SteadyDrop two(2);
  for (uint32_t at : {10000u, 20000u, 30000u, 40000u}) two.expect(LinkStep::Again, at);
  two.expect(LinkStep::Next, 45000);
  two.expect(LinkStep::Again, 55000);
  SteadyDrop late;
  assert(late.until(9000) == LinkStep::None);
  late.expect(LinkStep::Again, 39000, true);
}

// The address comes late: no new join for 30 s after the router accepted
// the panel, then one. An address just before that moment ends the outage.
static void lateLease() {
  Drop drop;
  assert(drop.until(9000) == LinkStep::None);
  drop.expect(LinkStep::Again, 39000, true);
  Drop good;
  assert(good.until(9000) == LinkStep::None);
  assert(good.until(39000, true) == LinkStep::None);
  assert(good.link.step(good.start + 39000, true, true, 1) == LinkStep::None);
}

// A router that accepts the panel and drops it again, over and over: the
// wait is not started anew by each time.
static void flappingRouter() {
  Drop drop;
  assert(drop.until(5000) == LinkStep::None);
  assert(drop.until(8000, true) == LinkStep::None);   // accepted at 5 s
  drop.expect(LinkStep::Again, 10000);                // dropped: a new join
  assert(drop.until(12000) == LinkStep::None);
  while (drop.passed < 41800) {                       // accepted again at 12 s
    assert(drop.until(drop.passed + 1000, true) == LinkStep::None);
    if (drop.passed < 29000) assert(drop.until(drop.passed + 200) == LinkStep::None);
  }
  drop.expect(LinkStep::Again, 42000, true);
}

// A router that never gives an address: each join has the same wait.
static void neverAnAddress() {
  Drop drop;
  drop.expect(LinkStep::Again, 30000, true);
  drop.expect(LinkStep::Again, 60100, true);   // accepted 0.1 s after the join
}

// Two networks: the next one after 45 s, with pauses of its own; it is not
// left while it is about to give an address.
static void twoNetworks() {
  Drop drop(2);
  drop.expect(LinkStep::Again, 10000);
  drop.expect(LinkStep::Again, 30000);
  drop.expect(LinkStep::Next, 45000);
  drop.expect(LinkStep::Again, 55000);
  drop.expect(LinkStep::Again, 75000);
  drop.expect(LinkStep::Next, 90000);
  Drop late(2);
  late.expect(LinkStep::Again, 10000);
  late.expect(LinkStep::Again, 30000);
  assert(late.until(44000) == LinkStep::None);
  late.expect(LinkStep::Next, 74000, true);
}

// The radio is switched off and on 10 minutes after the drop and then every
// 10 minutes, but not while the router is about to give an address. The
// joins go on in between. Never on the ESP32.
static void radioOffAndOn() {
  for (uint32_t from : {1000u, 0xffffffffu - 20000u}) {
    Drop drop(1, from);
    for (uint32_t radio : {600000u, 1200000u}) {
      for (LinkStep step; (step = drop.until(radio)) != LinkStep::None; drop.passed += 100)
        assert(step == LinkStep::Again);
      drop.expect(LinkStep::Radio, radio);
    }
    drop.expect(LinkStep::Again, 1210000);
  }
  Drop late;
  while (late.until(599000) != LinkStep::None) late.passed += 100;
  late.expect(LinkStep::Radio, 629000, true);
  SteadyDrop esp32;
  for (LinkStep step; (step = esp32.until(1300000)) != LinkStep::None; esp32.passed += 100)
    assert(step == LinkStep::Again);
}

// Back in between: the next drop starts from the beginning.
static void shortDrops() {
  Drop drop;
  drop.expect(LinkStep::Again, 10000);
  assert(drop.link.step(drop.start + 11000, true, true, 1) == LinkStep::None);
  drop.start += 500000;
  drop.passed = 0;
  drop.expect(LinkStep::Again, 10000);
}

// The rules of the ESP32 driver, as esp_wifi.h (ESP-IDF 5.5) describes them:
// a join and new settings are both refused while a join is running.
struct Esp32Driver {
  int network = 0;
  bool joining = false;
  bool connect() {
    if (joining) return false;   // ESP_ERR_WIFI_CONN
    return joining = true;
  }
  bool begin(int other) {
    if (joining) return false;   // ESP_ERR_WIFI_STATE
    network = other;
    return connect();
  }
  void disconnect() { joining = false; }
};

// The panel goes to the other network although the driver is still trying
// the first one, and a repeated join does not break off the running one.
static void otherNetworkOnEsp32() {
  Esp32Driver radio;
  assert(radio.connect());
  assert(!radio.begin(1) && radio.network == 0);   // without the fix
  uspmini::joinOther(radio, [&] { assert(radio.begin(1)); });
  assert(radio.network == 1 && radio.joining);
  assert(!radio.connect() && radio.joining);
}

int main() {
  otherNetworkOnEsp32();
  attemptAndGrace();
  pausesStayShort();
  timerWrap();
  singleNetworkKeepsTrying();
  backSoonAfterRefusals();
  mixedNetworks();
  lateAddress();
  staleAssociationGivesNoExtraWait();
  hotspotClient();
  noNetworks();
  phoneOnHotspotDoesNotHold();
  forgottenPageHoldsFiveMinutes();
  personTypingIsNotDisturbed();
  hotspotUseRules();
  routerOff();
  steadyPauses();
  lateLease();
  flappingRouter();
  neverAnAddress();
  twoNetworks();
  radioOffAndOn();
  shortDrops();
  std::puts("Wi-Fi retry policy: PASS");
}
