// A long air alert must not stop the other data from updating (#290).
//
// This is a model of MiniClient::service(): the same order of requests and
// the same rules from MiniPollPolicy.h, MiniPowerBudget.h and
// MiniPowerPoll.h, with a clock that is moved by hand. It plays an alert
// that lasts 24 and 72 hours and checks that
//   - every source is still updated about as often as without an alert,
//   - an alert check is not later than kPowerAlertSlackMs as long as every
//     optional request ends within its two time limits,
//   - nothing optional starts while the alert answer itself is old, except
//     the first schedule of a panel that has none yet.
// The model is not a measurement. On the panel a TLS connection can run
// past its time limit (see MiniClient::serviceLowPriority()), so the real
// delay of an alert check has to be measured on the device. The model also
// knows nothing of the content of the answers (midnight, a changed
// schedule) or of the real servers; low memory is only a time span in
// which optional requests may not start.
// Build: g++ -std=c++17 -I src tests/test_alert_feeds.cpp
#include <cstdio>
#include "MiniPollPolicy.h"
#include "MiniPowerBudget.h"
#include "MiniPowerPoll.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

constexpr uint32_t kMinuteMs = 60000UL;
constexpr uint32_t kHourMs = 60 * kMinuteMs;
constexpr uint32_t kAlertPauseMs = 10000UL;     // retryDelay(200, true, true)
constexpr uint32_t kAlertErrorPauseMs = 30000UL;
constexpr uint32_t kAlertTakesMs = 1500UL;
constexpr uint32_t kWeatherTakesMs = 1700UL;    // measured on the Ultra (#110)
constexpr uint32_t kShellyPollMs = 15000UL;     // as in MiniClient.cpp
constexpr uint32_t kShellyWorstMs = 5000UL;     // as in MiniClient.cpp
constexpr uint32_t kShellyTakesMs = 300UL;
constexpr uint32_t kShellyFreshMs = 60000UL;    // older Shelly data is "old"
constexpr uint32_t kStepMs = 50UL;              // one pass of the main loop
// The longest time an optional request may take: its two time limits.
constexpr uint32_t kSlowRequestMs = kPowerHandshakeMs + kPowerHttpMs;

// One source of data: how often it is asked and when it last answered.
struct Feed {
  uint32_t period = 0;       // the pause after a good answer
  uint32_t retry = 0;        // the pause after a failed request
  uint32_t at = 0;           // the end of the last request
  uint32_t delay = 0;        // the pause that runs now
  uint32_t goodAt = 0;       // the end of the last good request
  uint32_t firstGoodAt = 0;  // the end of the first good request
  uint32_t worstGap = 0;     // the longest time between two good answers
  bool tried = false, answered = false;
  bool due(uint32_t now) const { return !tried || uint32_t(now - at) >= delay; }
  void done(uint32_t now, bool ok = true) {
    tried = true;
    at = now;
    delay = ok ? period : retry;
    if (!ok) return;
    if (answered && uint32_t(now - goodAt) > worstGap) worstGap = uint32_t(now - goodAt);
    if (!answered) firstGoodAt = now;
    answered = true;
    goodAt = now;
  }
  // The longest time without a good answer in a play from `start` to
  // `end`: before the first one, between two, and after the last one.
  uint32_t worstWait(uint32_t start, uint32_t end) const {
    if (!answered) return uint32_t(end - start);
    uint32_t worst = worstGap;
    if (uint32_t(firstGoodAt - start) > worst) worst = uint32_t(firstGoodAt - start);
    if (uint32_t(end - goodAt) > worst) worst = uint32_t(end - goodAt);
    return worst;
  }
};

// The optional sources that share one turn, in the order of their bits in
// MiniClient.h (RunCity2 ... RunSports).
enum { kCity2, kUpdate, kCurrency, kCrypto, kAir, kFuel, kSports, kBackgroundCount };

// What one play of the model is given.
struct Scenario {
  uint32_t hours = 24;
  uint32_t requestTakesMs = 3000;   // an optional request (HTTPS)
  uint32_t alertDownFromMs = 0;     // the alert server does not answer
  uint32_t alertDownForMs = 0;      //   for this long (0: it always answers)
  uint32_t lowMemoryFromMs = 0;     // too little free memory for an
  uint32_t lowMemoryForMs = 0;      //   optional request, for this long
  uint32_t failPercent = 0;         // this share of the optional requests
                                    //   fails after its full time limits
};

// The state of the modelled panel.
struct Panel {
  Scenario plan;
  uint32_t start = 0xFFFF0000UL;    // millis() wraps around a minute later
  uint32_t now = start;
  uint32_t alertAt = 0, alertDelay = kAlertPauseMs, alertLateMax = 0;
  uint32_t doneAt = 0;
  uint32_t startedWhileOld = 0;     // optional requests during an old alert
  uint32_t dice = 12345;            // state of the failure generator
  bool alertTried = false, networkTried = false;
  uint8_t firstBackground = 1;
  AlertState alert;
  PowerPoll powerPoll;
  Feed weather, shelly, power, background[kBackgroundCount];

  bool alertServerUp() const {
    return uint32_t(now - start - plan.alertDownFromMs) >= plan.alertDownForMs;
  }
  // The memory and stack check before an optional request.
  bool memoryFree() const {
    return uint32_t(now - start - plan.lowMemoryFromMs) >= plan.lowMemoryForMs;
  }
  // One optional request: true when it is answered. A failed one takes
  // its full time limits.
  bool optionalRequest() {
    // The same row of failures in every run: a fixed simple generator.
    dice ^= dice << 13;
    dice ^= dice >> 17;
    dice ^= dice << 5;
    const bool ok = dice % 100 >= plan.failPercent;
    spend(ok ? plan.requestTakesMs : kPowerHandshakeMs + kPowerHttpMs);
    return ok;
  }
  // One request of `takes` milliseconds ends; the short network pause starts.
  void spend(uint32_t takes) {
    now += takes;
    doneAt = now;
    networkTried = true;
  }
};

// One alert check, as MiniClient::serviceAlertCheck().
static void alertCheck(Panel& p) {
  if (p.alertTried) {
    const uint32_t late = alertLateMs(p.now, p.alertAt, p.alertDelay);
    if (late > p.alertLateMax) p.alertLateMax = late;
  }
  p.alertTried = true;
  const bool answered = p.alertServerUp();
  p.spend(kAlertTakesMs);
  if (answered) p.alert.accept(true, p.now);
  p.alertAt = p.now;
  p.alertDelay = answered ? kAlertPauseMs : kAlertErrorPauseMs;
}

// The schedule: a summary, then the group. As MiniClient::servicePower()
// with MiniClient::powerBlockReason(): the request waits for free memory,
// and for a current alert answer once the panel has a schedule. A panel
// without a schedule (after a restart) asks for its first one in every
// alert state.
static bool powerStep(Panel& p, Alert state) {
  const bool hasSchedule = p.power.answered;
  const auto request = p.powerPoll.nextIf(p.now, [&p, state, hasSchedule]() {
    return p.memoryFree() && !(state == Alert::StaleActive && hasSchedule);
  });
  // A waiting group keeps this free time, also when it could not start.
  if (request == PowerRequest::None) return p.powerPoll.groupNext();
  if (hasSchedule && !backgroundAllowed(state)) ++p.startedWhileOld;
  const bool ok = p.optionalRequest();
  p.powerPoll.finish(request, p.now, ok, 200);
  if (ok && request == PowerRequest::Group) p.power.done(p.now);
  return true;
}

// The schedule, then one optional source. As MiniClient::serviceLowPriority().
static bool lowPriority(Panel& p, Alert state) {
  if (!powerWindow(p.now, p.alertAt, p.alertDelay) ||
      !powerWindow(p.now, p.weather.at, p.weather.period)) return false;
  if (powerStep(p, state)) return true;
  uint8_t due = 0;
  for (int i = 0; i < kBackgroundCount; i++)
    if (p.background[i].due(p.now)) due |= uint8_t(1u << i);
  // As MiniClient::lowPriorityReady(): the alert state and free memory.
  if (!due || !backgroundAllowed(state) || !p.memoryFree()) return false;
  const uint8_t turn = nextBackground(due, p.firstBackground);
  const bool ok = p.optionalRequest();
  for (int i = 0; i < kBackgroundCount; i++)
    if (turn == uint8_t(1u << i)) p.background[i].done(p.now, ok);
  return true;
}

// Weather and Shelly requests, which have their own place in the order.
static bool weatherStep(Panel& p) {
  if (!p.weather.due(p.now) ||
      !fitsBeforeCheck(p.now, p.alertAt, p.alertDelay, kWeatherFitMs)) return false;
  p.spend(kWeatherTakesMs);
  p.weather.done(p.now);
  return true;
}
static bool shellyStep(Panel& p) {
  if (!p.shelly.due(p.now) ||
      !fitsBeforeCheck(p.now, p.alertAt, p.alertDelay, kShellyWorstMs)) return false;
  p.spend(kShellyTakesMs);
  p.shelly.done(p.now);
  return true;
}

// One pass of MiniClient::service(), in the same order and with the same
// early returns: at most one request.
static void pass(Panel& p) {
  const bool alertDue =
      alertCheckDue(true, p.alertTried, p.now, p.alertAt, p.alertDelay);
  if (networkGapHolds(alertDue, p.networkTried, p.now, p.doneAt)) return;
  if (alertDue) { alertCheck(p); return; }
  if (weatherStep(p)) return;
  const Alert state = p.alert.state(p.now);
  // A waiting schedule group keeps the free time, so the Shelly is not
  // asked in this pass even when the group itself could not start.
  if (p.powerPoll.groupNext() && lowPriority(p, state)) return;
  if (shellyStep(p)) return;
  lowPriority(p, state);
}

// One turn of the main loop. A pass without a request takes kStepMs.
static void service(Panel& p) {
  const uint32_t before = p.now;
  pass(p);
  if (p.now == before) p.now += kStepMs;
}

// The usual pauses of the sources (after a good answer, after a failure).
static void setPauses(Panel& p) {
  p.weather.period = p.power.period = 15 * kMinuteMs;
  p.shelly.period = kShellyPollMs;
  Feed* b = p.background;
  b[kCity2].period = 15 * kMinuteMs;   b[kCity2].retry = kMinuteMs;
  b[kUpdate].period = 12 * kHourMs;    b[kUpdate].retry = kHourMs;
  b[kCurrency].period = kHourMs;       b[kCurrency].retry = 10 * kMinuteMs;
  b[kCrypto].period = 5 * kMinuteMs;   b[kCrypto].retry = 10 * kMinuteMs;
  b[kAir].period = kHourMs;            b[kAir].retry = 10 * kMinuteMs;
  b[kFuel].period = 3 * kHourMs;       b[kFuel].retry = 10 * kMinuteMs;
  b[kSports].period = 30 * kMinuteMs;  b[kSports].retry = 10 * kMinuteMs;
}

// Play one alert that lasts the whole time of the scenario.
static Panel play(const Scenario& plan) {
  Panel p;
  p.plan = plan;
  p.alertAt = p.doneAt = p.weather.at = p.now;
  p.powerPoll.reset(p.now);
  setPauses(p);
  // The length is counted from the start: millis() wraps around on the way.
  while (uint32_t(p.now - p.start) < plan.hours * kHourMs) service(p);
  return p;
}

// True when no source waited more than `extra` beyond its usual pause,
// the start and the end of the play included.
static bool allUpdated(const Panel& p, uint32_t extra) {
  bool ok = p.weather.worstWait(p.start, p.now) <= p.weather.period + extra &&
            p.power.worstWait(p.start, p.now) <= p.power.period + extra;
  for (const Feed& feed : p.background)
    ok = ok && feed.worstWait(p.start, p.now) <= feed.period + extra;
  return ok;
}

// True when the Shelly answered and its data never got old.
static bool shellyFresh(const Panel& p) {
  return p.shelly.answered && p.shelly.worstWait(p.start, p.now) < kShellyFreshMs;
}

static void testRules() {
  check("optional sources run without an alert and during a current one",
        backgroundAllowed(Alert::Clear) && backgroundAllowed(Alert::Active));
  check("they wait while the alert state is unknown or old",
        !backgroundAllowed(Alert::Unknown) && !backgroundAllowed(Alert::StaleActive));
}

static void testLongAlert(uint32_t hours) {
  Scenario plan;
  plan.hours = hours;
  const Panel p = play(plan);
  std::printf("%u h: schedule %u s, crypto %u s, Shelly %u s, alert late %u ms\n",
              unsigned(hours), unsigned(p.power.worstGap / 1000),
              unsigned(p.background[kCrypto].worstGap / 1000),
              unsigned(p.shelly.worstGap / 1000), unsigned(p.alertLateMax));
  check("every source keeps its usual pace (3 minutes of slack)",
        allUpdated(p, 3 * kMinuteMs));
  check("alert checks are on time", p.alertLateMax == 0);
  check("the Shelly data never gets old", shellyFresh(p));
}

static void testSlowServers() {
  Scenario plan;
  plan.requestTakesMs = kSlowRequestMs;   // every optional request is slow
  const Panel p = play(plan);
  check("slow servers, time limits hold: an alert check is late by the slack at most",
        p.alertLateMax <= kPowerAlertSlackMs);
  check("slow servers: every source is still updated (5 minutes of slack)",
        allUpdated(p, 5 * kMinuteMs));
  check("slow servers: the Shelly data never gets old", shellyFresh(p));
}

static void testFailingRequests() {
  Scenario plan;
  plan.failPercent = 25;   // slow failures between good answers
  const Panel p = play(plan);
  std::printf("a quarter of the requests fail: schedule %u s, Shelly %u s, alert late %u ms\n",
              unsigned(p.power.worstGap / 1000), unsigned(p.shelly.worstGap / 1000),
              unsigned(p.alertLateMax));
  check("failing requests, time limits hold: alert checks stay within the slack",
        p.alertLateMax <= kPowerAlertSlackMs);
  // A schedule update needs two good requests in a row and is tried again
  // 5 minutes after a failure, a failed rates request after 10. A source
  // can so miss several turns in a row; this is the same without an alert.
  // The check is only that no source is left without updates.
  check("failing requests: every source recovers (an hour of slack)",
        allUpdated(p, kHourMs));
  check("failing requests: the Shelly data never gets old", shellyFresh(p));
}

static void testLowMemory() {
  Scenario plan;
  plan.hours = 6;
  plan.lowMemoryFromMs = 2 * kHourMs;
  plan.lowMemoryForMs = 20 * kMinuteMs;
  const Panel p = play(plan);
  check("low memory: a schedule group that cannot start does not stop the Shelly",
        shellyFresh(p));
  check("low memory: alert checks are on time", p.alertLateMax == 0);
  check("low memory: the sources wait for memory, then catch up",
        !allUpdated(p, 10 * kMinuteMs) && allUpdated(p, 25 * kMinuteMs));
}

static void testAlertServerDown() {
  Scenario plan;
  plan.alertDownFromMs = 2 * kHourMs;
  plan.alertDownForMs = 20 * kMinuteMs;
  const Panel p = play(plan);
  check("an old alert answer: no optional request starts",
        p.startedWhileOld == 0);
  check("an old alert answer: the Shelly data never gets old", shellyFresh(p));
  check("an old alert answer: the sources wait for it, then catch up",
        !allUpdated(p, 10 * kMinuteMs) && allUpdated(p, 25 * kMinuteMs));
}

// A panel that starts while the alert server does not answer has no alert
// state and no schedule. It asks for the schedule (powerBlockReason()
// holds it back only when there is one) and for nothing else optional.
static void testFirstScheduleWithoutAlertState() {
  Scenario plan;
  plan.hours = 1;
  plan.alertDownForMs = 2 * kHourMs;   // down for the whole play
  const Panel p = play(plan);
  bool othersWaited = true;
  for (const Feed& feed : p.background) othersWaited = othersWaited && !feed.tried;
  check("no alert state yet: the first schedule is still fetched", p.power.answered);
  check("no alert state yet: the other optional sources wait", othersWaited);
  check("no alert state yet: the Shelly data never gets old", shellyFresh(p));
}

int main() {
  testRules();
  testLongAlert(24);
  testLongAlert(72);
  testSlowServers();
  testFailingRequests();
  testLowMemory();
  testAlertServerDown();
  testFirstScheduleWithoutAlertState();
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
