// A long air alert must not stop the other data from updating (#290).
//
// This is a model of MiniClient::service(): the same order of requests and
// the same rules from MiniPollPolicy.h, MiniPowerBudget.h and
// MiniPowerPoll.h, with a clock that is moved by hand. It plays an alert
// that lasts 24 and 72 hours and checks that
//   - every source is still updated about as often as without an alert,
//   - an alert check is never later than the allowed kPowerAlertSlackMs,
//   - nothing optional starts while the alert answer itself is old.
// The model knows nothing of memory, of the content of the answers
// (midnight, a changed schedule) or of the real servers.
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
  uint32_t at = 0;           // the end of the last request
  uint32_t worstGap = 0;     // the longest time between two good answers
  bool tried = false;
  bool due(uint32_t now) const { return !tried || uint32_t(now - at) >= period; }
  void done(uint32_t now) {
    if (tried && uint32_t(now - at) > worstGap) worstGap = uint32_t(now - at);
    tried = true;
    at = now;
  }
};

// The optional sources that share one turn (MiniClient::backgroundTurn()).
enum { kCity2, kCurrency, kCrypto, kAir, kBackgroundCount };

// What one play of the model is given.
struct Scenario {
  uint32_t hours = 24;
  uint32_t requestTakesMs = 3000;   // an optional request (HTTPS)
  uint32_t alertDownFromMs = 0;     // the alert server does not answer
  uint32_t alertDownForMs = 0;      //   for this long (0: it always answers)
};

// The state of the modelled panel.
struct Panel {
  Scenario plan;
  uint32_t start = 0xFFFF0000UL;    // millis() wraps around a minute later
  uint32_t now = start;
  uint32_t alertAt = 0, alertDelay = kAlertPauseMs, alertLateMax = 0;
  uint32_t doneAt = 0;
  uint32_t startedWhileOld = 0;     // optional requests during an old alert
  bool alertTried = false, networkTried = false;
  uint8_t firstBackground = 1;
  AlertState alert;
  PowerPoll powerPoll;
  Feed weather, shelly, power, background[kBackgroundCount];

  bool alertServerUp() const {
    return uint32_t(now - start - plan.alertDownFromMs) >= plan.alertDownForMs;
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

// The schedule: a summary, then the group. As MiniClient::servicePower().
static bool powerStep(Panel& p, Alert state) {
  // The panel has a schedule, so an old alert answer holds the request back.
  const auto request = p.powerPoll.nextIf(p.now, [state]() {
    return state != Alert::StaleActive;
  });
  if (request == PowerRequest::None) return p.powerPoll.groupNext();
  if (!backgroundAllowed(state)) ++p.startedWhileOld;
  p.spend(p.plan.requestTakesMs);
  p.powerPoll.finish(request, p.now, true, 200);
  if (request == PowerRequest::Group) p.power.done(p.now);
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
  if (!due || !backgroundAllowed(state)) return false;
  const uint8_t turn = nextBackground(due, p.firstBackground);
  p.spend(p.plan.requestTakesMs);
  for (int i = 0; i < kBackgroundCount; i++)
    if (turn == uint8_t(1u << i)) p.background[i].done(p.now);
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

// One pass of MiniClient::service(): at most one request.
static void service(Panel& p) {
  const bool alertDue =
      alertCheckDue(true, p.alertTried, p.now, p.alertAt, p.alertDelay);
  if (networkGapHolds(alertDue, p.networkTried, p.now, p.doneAt)) { p.now += kStepMs; return; }
  if (alertDue) { alertCheck(p); return; }
  if (weatherStep(p)) return;
  const Alert state = p.alert.state(p.now);
  // A schedule request that only waits for its turn takes no time itself.
  const uint32_t before = p.now;
  if (p.powerPoll.groupNext() && lowPriority(p, state) && p.now != before) return;
  if (shellyStep(p)) return;
  if (lowPriority(p, state) && p.now != before) return;
  p.now += kStepMs;
}

// Play one alert that lasts the whole time of the scenario.
static Panel play(const Scenario& plan) {
  Panel p;
  p.plan = plan;
  p.alertAt = p.doneAt = p.weather.at = p.now;
  p.powerPoll.reset(p.now);
  p.weather.period = p.power.period = 15 * kMinuteMs;
  p.shelly.period = kShellyPollMs;
  p.background[kCity2].period = 15 * kMinuteMs;
  p.background[kCurrency].period = kHourMs;
  p.background[kCrypto].period = 5 * kMinuteMs;
  p.background[kAir].period = kHourMs;
  // The length is counted from the start: millis() wraps around on the way.
  while (uint32_t(p.now - p.start) < plan.hours * kHourMs) service(p);
  return p;
}

// True when no source waited more than `extra` beyond its usual pause.
static bool allUpdated(const Panel& p, uint32_t extra) {
  bool ok = p.weather.worstGap <= p.weather.period + extra &&
            p.power.worstGap <= p.power.period + extra &&
            p.power.tried && p.weather.tried;
  for (const Feed& feed : p.background)
    ok = ok && feed.tried && feed.worstGap <= feed.period + extra;
  return ok;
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
  check("the Shelly data never gets old", p.shelly.worstGap < kShellyFreshMs);
}

static void testSlowServers() {
  Scenario plan;
  plan.requestTakesMs = kSlowRequestMs;   // every optional request hangs
  const Panel p = play(plan);
  check("slow servers: an alert check is late by the allowed time at most",
        p.alertLateMax <= kPowerAlertSlackMs);
  check("slow servers: every source is still updated (5 minutes of slack)",
        allUpdated(p, 5 * kMinuteMs));
  check("slow servers: the Shelly data never gets old",
        p.shelly.worstGap < kShellyFreshMs);
}

static void testAlertServerDown() {
  Scenario plan;
  plan.alertDownFromMs = 2 * kHourMs;
  plan.alertDownForMs = 20 * kMinuteMs;
  const Panel p = play(plan);
  check("an old alert answer: no optional request starts",
        p.startedWhileOld == 0);
  check("an old alert answer: the sources wait for it, then catch up",
        !allUpdated(p, 10 * kMinuteMs) && allUpdated(p, 25 * kMinuteMs));
}

int main() {
  testRules();
  testLongAlert(24);
  testLongAlert(72);
  testSlowServers();
  testAlertServerDown();
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
