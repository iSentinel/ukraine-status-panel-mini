// A long air alert must not stop the other data from updating (#290).
//
// This is a model of MiniClient::service(): the same order of requests and
// the same rules from MiniPollPolicy.h, MiniPowerBudget.h and
// MiniPowerPoll.h, with a clock that is moved by hand. It plays an alert
// that lasts 24 and 72 hours and checks that
//   - every source is still updated about as often as without an alert,
//   - an alert check is not later than kPowerAlertSlackMs as long as every
//     optional request ends within its two time limits,
//   - when the alert server stops answering, nothing optional starts for
//     kAlertSilenceHoldMs (except the first schedule of a panel that has
//     none yet), and after that the other data is updated again, also when
//     the alert server stays silent for days,
//   - the same holds in the regional mode (for example Zaporizhzhia), where
//     the list of targets is read as well during an alert,
//   - the same holds in Kyiv with the alert map on, which reads the list of
//     all regions once a minute (MiniAlertMap.h).
// The model is not a measurement. On the panel a TLS connection can run
// past its time limit (see MiniClient::serviceLowPriority()), so the real
// delay of an alert check has to be measured on the device. The model also
// knows nothing of the content of the answers (midnight, a changed
// schedule) or of the real servers; low memory is only a time span in
// which optional requests may not start.
// Build: g++ -std=c++17 -I src tests/test_alert_feeds.cpp
#include <cstdio>
#include "MiniAlertMap.h"
#include <initializer_list>
#include <cstring>
#include "MiniAlertSuccess.h"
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
constexpr uint32_t kAlertErrorPauseMs = 30000UL;   // after the first short pauses
constexpr uint32_t kAlertTakesMs = 1500UL;     // a usual alert check
constexpr uint32_t kWeatherTakesMs = 1700UL;    // measured on the Ultra (#110)
constexpr uint32_t kShellyPollMs = 15000UL;     // as in MiniClient.cpp
constexpr uint32_t kShellyWorstMs = 5000UL;     // as in MiniClient.cpp
constexpr uint32_t kShellyTakesMs = 300UL;
constexpr uint32_t kShellyFreshMs = 60000UL;    // older Shelly data is "old"
constexpr uint32_t kTargetsPollMs = 90000UL;    // as in MiniClient.cpp
constexpr uint32_t kTargetsWorstMs = 7500UL;    // as in MiniClient.cpp
constexpr uint32_t kTargetsRetryMs = 180000UL;  // as in MiniClient.cpp
constexpr uint32_t kTargetsTakesMs = 2000UL;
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
  uint32_t alertTakesMs = kAlertTakesMs;
  uint32_t requestTakesMs = 3000;   // an optional request (HTTPS)
  uint32_t alertDownFromMs = 0;     // the alert server does not answer
  uint32_t alertDownForMs = 0;      //   for this long (0: it always answers)
  const char* alertRow = "";        // while it is down, its checks end in this
                                    //   order, again and again: s not sent for
                                    //   lack of memory, f failed, g good
                                    //   ("": every check fails)
  uint32_t lowMemoryFromMs = 0;     // too little free memory for an
  uint32_t lowMemoryForMs = 0;      //   optional request, for this long
  bool regional = false;            // alerts of a region, with its targets
  uint32_t targetsTakesMs = kTargetsTakesMs;   // a good targets request
  bool alertMap = false;            // Kyiv with the alert map screen on
  bool mapKinds = false;            // threat signs on the map, in any place
  uint32_t failPercent = 0;         // this share of the optional requests
                                    //   fails after its full time limits
  uint32_t groupFailEvery = 0;      // every such schedule group request fails
                                    //   as well (0: none, 2: every second)
  uint32_t startAt = 0xFFFF0000UL;  // millis() at the start of the play; it
                                    //   wraps around a minute later
};

// The state of the modelled panel.
struct Panel {
  Scenario plan;
  uint32_t start = 0, now = 0;      // set by play()
  uint32_t alertAt = 0, alertDelay = kAlertPauseMs, alertLateMax = 0;
  uint32_t alertGood = 0, alertFailed = 0;   // alert checks, as the status counters
  uint32_t alertDownChecks = 0;     // checks made while the server is down
  uint32_t doneAt = 0;
  // A group request that starts is not yet a new schedule: it can fail.
  // `power` below records only the good answers.
  uint32_t groupsLostInRow = 0;     // schedule groups that did not start
  uint32_t groupsLostMax = 0;       //   within 15 s, one after another
  uint32_t groupsStarted = 0;       // group requests sent
  uint32_t groupsGood = 0;          // group requests with a good answer
  uint32_t groupLatestMs = 0;       // the longest time from the end of a
  uint32_t summaryAt = 0;           //   summary to the start of its group
  uint32_t startedInHold = 0;       // optional requests in the first
                                    //   minutes of a silent alert server
  uint32_t mapWithoutAlerts = 0;    // map requests while the alert server
                                    //   is silent, after the hold
  AlertSuccess alertSuccess;        // the last valid alert answer
  AlertRetry alertRetry;            // failed alert checks in a row
  uint32_t dice = 12345;            // state of the failure generator
  bool alertTried = false, networkTried = false;
  uint8_t firstBackground = 1;
  AlertState alert;
  PowerPoll powerPoll;
  Feed weather, shelly, power, targets, map, kinds, background[kBackgroundCount];

  bool alertServerUp() const {
    return uint32_t(now - start - plan.alertDownFromMs) >= plan.alertDownForMs;
  }
  // As MiniClient::alertSilentMs(), with the record of the firmware. That
  // record counts from the start of the panel, where millis() is 0, so it
  // is given the time since `start`.
  uint32_t silentMs() const { return alertSuccess.silentMs(now - start); }
  // The memory and stack check before an optional request.
  bool memoryFree() const {
    return uint32_t(now - start - plan.lowMemoryFromMs) >= plan.lowMemoryForMs;
  }
  // One optional request: true when it is answered. A failed one takes
  // its full time limits.
  bool optionalRequest(bool mayWork = true) {
    const bool ok = lucky() && mayWork;
    spend(ok ? plan.requestTakesMs : kPowerHandshakeMs + kPowerHttpMs);
    return ok;
  }
  // False for plan.failPercent of the calls. The same row of failures in
  // every run: a fixed simple generator.
  bool lucky() {
    dice ^= dice << 13;
    dice ^= dice >> 17;
    dice ^= dice << 5;
    return dice % 100 >= plan.failPercent;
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
  char end = 'g';
  if (!p.alertServerUp()) {
    const char* row = p.plan.alertRow[0] ? p.plan.alertRow : "f";
    end = row[p.alertDownChecks++ % strlen(row)];
  }
  const bool answered = end == 'g', skipped = end == 's';
  p.spend(skipped ? kStepMs : p.plan.alertTakesMs);
  ++(answered ? p.alertGood : p.alertFailed);
  if (answered) {
    p.alert.accept(true, p.now);
    p.alertSuccess.note(p.now - p.start);
  }
  p.alertAt = p.now;
  p.alertDelay = answered ? alertRetryDelay(200, "", p.alertRetry)
                          : alertRetryDelay(skipped ? 0 : -1,
                                skipped ? "TLS heap after trust" : "no answer", p.alertRetry);
}

// The schedule: a summary, then the group. As MiniClient::servicePower()
// with MiniClient::powerBlockReason(): the request waits for free memory,
// and in the first minutes of an old alert answer once the panel has a
// schedule. A panel without a schedule (after a restart) asks for its
// first one in every alert state.
static bool powerStep(Panel& p, Alert state) {
  const bool hasSchedule = p.power.answered;
  const bool hold = !backgroundAllowed(state, p.silentMs());
  const bool groupWaited = p.powerPoll.groupNext();
  const auto request = p.powerPoll.nextIf(p.now, [&p, state, hold, hasSchedule]() {
    return p.memoryFree() && !(state == Alert::StaleActive && hold && hasSchedule);
  });
  if (groupWaited && !p.powerPoll.groupNext()) ++p.groupsLostInRow;
  if (p.groupsLostInRow > p.groupsLostMax) p.groupsLostMax = p.groupsLostInRow;
  // A waiting group keeps this free time, also when it could not start.
  if (request == PowerRequest::None) return p.powerPoll.groupNext();
  if (hasSchedule && hold) ++p.startedInHold;
  if (request == PowerRequest::Summary) {
    const bool ok = p.optionalRequest();
    p.powerPoll.finish(request, p.now, ok, 200);
    p.summaryAt = p.now;
    return true;
  }
  p.groupsLostInRow = 0;
  ++p.groupsStarted;
  const uint32_t waited = uint32_t(p.now - p.summaryAt);
  if (waited > p.groupLatestMs) p.groupLatestMs = waited;
  const uint32_t every = p.plan.groupFailEvery;
  const bool ok = p.optionalRequest(every == 0 || p.groupsStarted % every != 0);
  p.powerPoll.finish(request, p.now, ok, 200);
  if (ok) { ++p.groupsGood; p.power.done(p.now); }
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
  if (!due || !backgroundAllowed(state, p.silentMs()) || !p.memoryFree()) return false;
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
// The targets of the region, as MiniClient::targetsDue(): only in the
// regional mode and while the alert is reported. A failed request takes
// its whole time limit and is tried again three minutes later.
static bool targetsStep(Panel& p) {
  if (!p.plan.regional || p.alert.state(p.now) != Alert::Active) return false;
  if (!p.targets.due(p.now) ||
      !fitsBeforeCheck(p.now, p.alertAt, p.alertDelay, kTargetsWorstMs)) return false;
  const bool ok = p.lucky();
  p.spend(ok ? p.plan.targetsTakesMs : kTargetsWorstMs);
  p.targets.done(p.now, ok);
  return true;
}
// The map's own request, as MiniClient::alertMapDue(): it keeps the same
// time limits as the targets.
static bool mapStep(Panel& p) {
  if (!p.plan.alertMap || !p.map.due(p.now) ||
      !fitsBeforeCheck(p.now, p.alertAt, p.alertDelay, kTargetsWorstMs) ||
      !backgroundAllowed(p.alert.state(p.now), p.silentMs()) || !p.memoryFree()) return false;
  if (!backgroundAllowed(p.alert.state(p.now), 0)) ++p.mapWithoutAlerts;
  const bool ok = p.lucky();
  p.spend(ok ? p.plan.targetsTakesMs : kTargetsWorstMs);
  p.map.done(p.now, ok);
  return true;
}
// The map's request for the target list, as MiniClient::mapKindsDue(): not
// during the alert of the own region, whose targetsStep() brings the kinds.
static bool kindsStep(Panel& p) {
  if (!p.plan.mapKinds || !p.kinds.due(p.now) ||
      (p.plan.regional && p.alert.state(p.now) == Alert::Active) ||
      !fitsBeforeCheck(p.now, p.alertAt, p.alertDelay, kTargetsWorstMs) ||
      !backgroundAllowed(p.alert.state(p.now), p.silentMs()) || !p.memoryFree()) return false;
  const bool ok = p.lucky();
  p.spend(ok ? p.plan.targetsTakesMs : kTargetsWorstMs);
  p.kinds.done(p.now, ok);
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
  const Alert state = p.alert.state(p.now);
  // A waiting schedule group keeps the free time, so the targets and the
  // Shelly are not asked in this pass even when the group itself could not
  // start.
  if (p.powerPoll.groupNext() && lowPriority(p, state)) return;
  if (targetsStep(p)) return;
  if (weatherStep(p)) return;
  if (mapStep(p)) return;
  if (kindsStep(p)) return;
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
  p.targets.period = kTargetsPollMs;
  p.targets.retry = kTargetsRetryMs;
  p.map.period = p.map.retry = mapDelay(200);
  p.kinds.period = p.kinds.retry = mapKindsDelay(false);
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
  p.start = p.now = plan.startAt;
  p.alertAt = p.doneAt = p.weather.at = p.now;
  p.powerPoll.reset(p.now);
  setPauses(p);
  // The first check for new firmware waits 10 minutes after the start
  // (kUpdateFirstMs in MiniClient.cpp); every other source is asked at once.
  p.background[kUpdate].tried = true;
  p.background[kUpdate].at = p.now;
  p.background[kUpdate].delay = 10 * kMinuteMs;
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
        backgroundAllowed(Alert::Clear, 0) && backgroundAllowed(Alert::Active, 0));
  const uint32_t hold = kAlertSilenceHoldMs;
  check("they wait in the first minutes of an unknown or old alert state",
        !backgroundAllowed(Alert::Unknown, 0) && !backgroundAllowed(Alert::StaleActive, 0) &&
        !backgroundAllowed(Alert::Unknown, hold - 1) &&
        !backgroundAllowed(Alert::StaleActive, hold - 1));
  check("after that they run again, however long the alert server is silent",
        backgroundAllowed(Alert::Unknown, hold) && backgroundAllowed(Alert::StaleActive, hold) &&
        backgroundAllowed(Alert::StaleActive, UINT32_MAX));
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
  check("a silent alert server: no optional request in the first minutes",
        p.startedInHold == 0);
  check("a silent alert server: the Shelly data never gets old", shellyFresh(p));
  check("a silent alert server: the sources go on after the short wait",
        allUpdated(p, 5 * kMinuteMs));
}

// Alert checks that end in every kind of trouble for many hours: not sent
// for lack of memory, failed, good now and then. The short pauses after
// them (3, 5, 10, 20 s) leave less room for the other requests, and the
// other data must still come. With a 5 s pause after every single failure
// the Shelly took each free time between a failed and a good check, and
// the schedule and the rates were never asked ("fg").
static void testAlertTrouble() {
  for (const char* row : {"s", "sf", "ssssssf", "fg", "sg", "gggf", "ffffg", "sfg", "sfffssg",
                          "ggggggggggggf", "ggggggggggggfff"}) {
    Scenario plan;
    plan.hours = 24;
    plan.alertDownFromMs = kHourMs;
    plan.alertDownForMs = 24 * kHourMs;
    plan.alertRow = row;
    const Panel p = play(plan);
    std::printf("alert checks end in \"%s\": schedule %u s, crypto %u s, Shelly %u s, "
                "alert late %u ms\n", row,
                unsigned(p.power.worstWait(p.start, p.now) / 1000),
                unsigned(p.background[kCrypto].worstWait(p.start, p.now) / 1000),
                unsigned(p.shelly.worstWait(p.start, p.now) / 1000), unsigned(p.alertLateMax));
    check("trouble with alert checks: every source goes on (5 minutes of slack)",
          allUpdated(p, 5 * kMinuteMs));
    check("trouble with alert checks: the Shelly data never gets old", shellyFresh(p));
    check("trouble with alert checks: they stay within the slack",
          p.alertLateMax <= kPowerAlertSlackMs);
  }
}

// The alert server is silent from the second hour to the end of a play of
// three days. The other data must not stop with it.
static void testAlertServerDownForDays() {
  Scenario plan;
  plan.hours = 72;
  plan.alertDownFromMs = kHourMs;
  plan.alertDownForMs = 72 * kHourMs;
  const Panel p = play(plan);
  check("alert server silent for days: every source keeps its pace",
        allUpdated(p, 5 * kMinuteMs));
  check("alert server silent for days: the Shelly data never gets old", shellyFresh(p));
  check("alert server silent for days: alert tries stay on time", p.alertLateMax == 0);
}

// A panel that starts while the alert server does not answer has no alert
// state and no schedule. It asks for the schedule at once (powerBlockReason()
// holds it back only when there is one); the other optional sources start
// after kAlertSilenceHoldMs.
static void testStartWithoutAlertState() {
  Scenario plan;
  plan.hours = 2;
  plan.alertDownForMs = 3 * kHourMs;   // down for the whole play
  const Panel p = play(plan);
  bool othersWaited = true;
  for (const Feed& feed : p.background)
    othersWaited = othersWaited && feed.answered &&
                   uint32_t(feed.firstGoodAt - p.start) >= kAlertSilenceHoldMs;
  check("no alert state yet: the first schedule is fetched without the wait",
        p.power.answered && uint32_t(p.power.firstGoodAt - p.start) < kAlertSilenceHoldMs);
  check("no alert state yet: the other sources start after the short wait", othersWaited);
  check("no alert state yet: every source is then updated", allUpdated(p, 5 * kMinuteMs));
  check("no alert state yet: the Shelly data never gets old", shellyFresh(p));
}

// The time from the start of the panel to the first data of its slowest
// source; the whole play when a source got none. The check for new
// firmware is not data on a screen and has its own check.
static uint32_t firstDataMs(const Panel& p) {
  uint32_t worst = 0;
  const auto take = [&p, &worst](const Feed& feed) {
    const uint32_t wait = feed.answered ? uint32_t(feed.firstGoodAt - p.start)
                                        : uint32_t(p.now - p.start);
    if (wait > worst) worst = wait;
  };
  take(p.weather);
  take(p.shelly);
  take(p.power);
  if (p.plan.regional) take(p.targets);
  for (int i = 0; i < kBackgroundCount; i++)
    if (i != kUpdate) take(p.background[i]);
  return worst;
}

// True when no alert check was left out in a play of `playMs`: while the
// alert server answers, a check comes at least every pause plus its own
// time plus the slack; while it is silent, every check fails and, after the
// first short pauses, no more often than the usual pause after an error.
static bool alertChecksKept(const Panel& p, uint32_t playMs) {
  const uint32_t downMs = p.plan.alertDownForMs;
  const uint32_t cycleMs = kAlertPauseMs + kAlertTakesMs + kPowerAlertSlackMs;
  const uint32_t leastGood = (playMs - downMs) / cycleMs - 1;
  const uint32_t mostFailed = downMs / kAlertErrorPauseMs + 1 + kShortAlertErrors;
  return p.alertGood >= leastGood && p.alertFailed <= mostFailed &&
         (downMs == 0 || p.alertFailed > 0);
}

// One start of the panel while an alert is already on: prints and gives
// the time to the first data of the slowest source.
static uint32_t startInAlert(const char* name, Scenario plan) {
  plan.hours = 1;
  const Panel p = play(plan);
  const uint32_t all = firstDataMs(p);
  const uint32_t update = uint32_t(p.background[kUpdate].firstGoodAt - p.start);
  std::printf("start in an alert, %s: schedule after %u s, everything after %u s, "
              "firmware check after %u s, alert checks %u good and %u failed\n", name,
              unsigned((p.power.firstGoodAt - p.start) / 1000), unsigned(all / 1000),
              unsigned(update / 1000), unsigned(p.alertGood), unsigned(p.alertFailed));
  check("start in an alert: the check for new firmware waits its 10 minutes, not 15",
        p.background[kUpdate].answered && update >= 10 * kMinuteMs &&
            update <= 15 * kMinuteMs);
  check("start in an alert: alert checks stay within the slack",
        p.alertLateMax <= kPowerAlertSlackMs);
  check("start in an alert: no alert check is left out",
        alertChecksKept(p, plan.hours * kHourMs));
  return all;
}

// The panel is switched on (or restarts) while the alert is already on.
// It has no old data, so every screen is empty until its first answer:
// each source must get one within minutes. Mandatory test (owner's
// decision of 2026-12-23).
static void testStartDuringAlert() {
  check("start in an alert, city: every source has data within 5 minutes",
        startInAlert("city", Scenario{}) <= 5 * kMinuteMs);
  Scenario region;
  region.regional = true;
  check("start in an alert, region: every source has data within 6 minutes",
        startInAlert("region", region) <= 6 * kMinuteMs);
  Scenario silent;
  silent.alertDownForMs = 20 * kMinuteMs;   // no alert answer from the start
  const uint32_t hold = kAlertSilenceHoldMs;
  check("start in a city with a silent alert server: everything within the hold "
        "and 3 minutes",
        startInAlert("city, silent alert server", silent) <= hold + 3 * kMinuteMs);
  // A region whose alert server is silent for the first 5 minutes. The
  // targets are read only once the alert is known, so they come after
  // the first valid alert answer; the other sources do not wait for it.
  Scenario late = region;
  late.alertDownForMs = 5 * kMinuteMs;
  check("start in a region, alert server silent for 5 minutes: the targets and "
        "everything else within 2 minutes of the first alert answer",
        startInAlert("region, alert server silent for 5 minutes", late) <=
            late.alertDownForMs + 2 * kMinuteMs);
  Scenario bad = region;
  bad.requestTakesMs = kSlowRequestMs;
  bad.targetsTakesMs = kTargetsWorstMs;
  bad.failPercent = 25;
  // The schedule needs two good requests in a row and waits 5 minutes
  // after a failed one, so on such a link it is the last to come.
  check("start in an alert, region on a bad link: everything within 30 minutes",
        startInAlert("region, bad link", bad) <= 30 * kMinuteMs);
}

// Kyiv with the alert map on. The map must stay fresh, and neither the
// alert checks nor the other sources may notice it.
static void testAlertMap() {
  Scenario plan;
  plan.alertMap = true;
  const Panel p = play(plan);
  std::printf("alert map: list %u s, schedule %u s, alert late %u ms\n",
              unsigned(p.map.worstGap / 1000), unsigned(p.power.worstGap / 1000),
              unsigned(p.alertLateMax));
  check("alert map: alert checks are on time", p.alertLateMax == 0);
  check("alert map: the map never gets old",
        p.map.answered && p.map.worstWait(p.start, p.now) < kMapFreshMs);
  check("alert map: every source keeps its usual pace (3 minutes of slack)",
        allUpdated(p, 3 * kMinuteMs));
  check("alert map: the Shelly data never gets old", shellyFresh(p));

  Scenario slow = plan;   // every request of the map takes its whole limit
  slow.targetsTakesMs = kTargetsWorstMs;
  const Panel s = play(slow);
  check("alert map, slow NEPTUN: alert checks are on time", s.alertLateMax == 0);
  check("alert map, slow NEPTUN: every source is still updated (5 minutes of slack)",
        allUpdated(s, 5 * kMinuteMs));

  Scenario down = plan;   // the alert server is silent for a minute and a half
  down.hours = 1;
  down.alertDownFromMs = 20 * kMinuteMs;
  down.alertDownForMs = 90000;
  check("alert map: no request in the first minutes of a silent alert server",
        play(down).mapWithoutAlerts == 0);
}

// The threat signs on the map: one more list every two minutes. In Kyiv it
// comes on top of the map's own list, in a region it is the only request of
// the map. Alert checks stay on time and every source keeps coming.
static void testMapKinds() {
  for (const bool regional : {false, true}) {
    Scenario plan;
    plan.regional = regional;
    plan.alertMap = !regional;
    plan.mapKinds = true;
    const Panel p = play(plan);
    std::printf("map signs, %s: kinds %u s, schedule %u s, alert late %u ms\n",
                regional ? "region" : "Kyiv", unsigned(p.kinds.worstGap / 1000),
                unsigned(p.power.worstGap / 1000), unsigned(p.alertLateMax));
    check("map signs: alert checks are on time", p.alertLateMax == 0);
    check("map signs: every source keeps its usual pace (3 minutes of slack)",
          allUpdated(p, 3 * kMinuteMs));
    check("map signs: the Shelly data never gets old", shellyFresh(p));
    if (!regional) {
      check("map signs: the kinds never get old",
            p.kinds.answered && p.kinds.worstWait(p.start, p.now) < kMapKindsFreshMs);
      check("map signs: the levels never get old",
            p.map.answered && p.map.worstWait(p.start, p.now) < kMapFreshMs);
    }
    plan.targetsTakesMs = kTargetsWorstMs;   // every list takes its whole limit
    const Panel slow = play(plan);
    check("map signs, slow NEPTUN: alert checks are on time", slow.alertLateMax == 0);
    check("map signs, slow NEPTUN: every source is still updated (5 minutes of slack)",
          allUpdated(slow, 5 * kMinuteMs));
  }
}

// The map list must not take the turn of the second schedule request again
// and again (#326). That happens only with some lengths of the requests,
// so many are tried. With the map asked before a waiting schedule group
// this test fails.
static void testAlertMapManyLengths() {
  uint32_t schedule = 0, map = 0, late = 0;
  bool shelly = true;
  const auto most = [](uint32_t& worst, uint32_t value) { if (value > worst) worst = value; };
  Scenario plan;
  plan.hours = 12;
  plan.alertMap = true;
  for (plan.alertTakesMs = 1100; plan.alertTakesMs <= 1900; plan.alertTakesMs += 100)
    for (plan.targetsTakesMs = 1000; plan.targetsTakesMs <= 4000; plan.targetsTakesMs += 500)
      for (plan.requestTakesMs = 2800; plan.requestTakesMs <= 3600; plan.requestTakesMs += 200) {
        const Panel p = play(plan);
        most(schedule, p.power.worstWait(p.start, p.now));
        most(map, p.map.worstWait(p.start, p.now));
        most(late, p.alertLateMax);
        shelly = shelly && shellyFresh(p);
      }
  std::printf("alert map, many request lengths: list %u s, schedule %u s, alert late %u ms\n",
              unsigned(map / 1000), unsigned(schedule / 1000), unsigned(late));
  check("alert map, many lengths: good schedules at their usual pace (4 minutes of slack)",
        schedule <= 19 * kMinuteMs);
  check("alert map, many lengths: the map never gets old", map < kMapFreshMs);
  check("alert map, many lengths: alert checks are on time", late == 0);
  check("alert map, many lengths: the Shelly data never gets old", shelly);
}

// An alert of five days in the regional mode (for example Zaporizhzhia):
// the targets of the region are read every 90 s on top of everything else.
static void testRegionalAlertForDays() {
  Scenario plan;
  plan.hours = 120;
  plan.regional = true;
  const Panel p = play(plan);
  std::printf("region, 120 h: schedule %u s, targets %u s, Shelly %u s, alert late %u ms\n",
              unsigned(p.power.worstWait(p.start, p.now) / 1000),
              unsigned(p.targets.worstWait(p.start, p.now) / 1000),
              unsigned(p.shelly.worstWait(p.start, p.now) / 1000), unsigned(p.alertLateMax));
  // The targets take a free time every 90 s, so the others wait a little
  // longer than in a city: crypto prices (every 5 minutes) up to 8.5.
  check("region, 5 days: every source keeps its usual pace (4 minutes of slack)",
        allUpdated(p, 4 * kMinuteMs));
  check("region, 5 days: the targets are read about every 90 s",
        p.targets.worstWait(p.start, p.now) <= kTargetsPollMs + kMinuteMs);
  check("region, 5 days: alert checks are on time", p.alertLateMax == 0);
  check("region, 5 days: the Shelly data never gets old", shellyFresh(p));
}

// The requests of the panel follow the alert checks, so with some lengths
// of the requests the target list and the second request of the schedule
// (the group) want the same free time again and again. On the Ultra the
// list took it four times in a row and the schedule came 6 minutes late;
// in this model it was hours for some lengths (#326). Tried here with many
// lengths around those measured on the panel (alert 1.2 to 1.7 s, schedule
// 3.1 to 3.3 s; the length of a list request is not known).
static void testTargetsLeaveTheGroupItsTurn() {
  uint32_t lost = 0, schedule = 0, targets = 0, late = 0;
  bool updated = true, shelly = true;
  const auto most = [](uint32_t& worst, uint32_t value) { if (value > worst) worst = value; };
  Scenario plan;
  plan.hours = 12;
  plan.regional = true;
  for (plan.alertTakesMs = 1100; plan.alertTakesMs <= 1900; plan.alertTakesMs += 100)
    for (plan.targetsTakesMs = 1000; plan.targetsTakesMs <= 4000; plan.targetsTakesMs += 500)
      for (plan.requestTakesMs = 2800; plan.requestTakesMs <= 3600; plan.requestTakesMs += 200) {
        const Panel p = play(plan);
        most(lost, p.groupsLostMax);
        most(schedule, p.power.worstWait(p.start, p.now));
        most(targets, p.targets.worstWait(p.start, p.now));
        most(late, p.alertLateMax);
        updated = updated && allUpdated(p, 5 * kMinuteMs);
        shelly = shelly && shellyFresh(p);
      }
  std::printf("region, many request lengths: groups lost in a row %u, schedule %u s, "
              "targets %u s, alert late %u ms\n", unsigned(lost),
              unsigned(schedule / 1000), unsigned(targets / 1000), unsigned(late));
  check("two schedule groups in a row never miss their start", lost <= 1);
  check("good schedules come at their usual pace (3 minutes of slack)",
        schedule <= 18 * kMinuteMs);
  check("the targets wait for one more alert check at most",
        targets <= kTargetsPollMs + 30000UL);
  check("alert checks are on time with every length", late == 0);
  check("every other source keeps its pace (5 minutes of slack)", updated && shelly);
}

// A schedule group that cannot start for lack of memory gives up after its
// 15 s: the targets are still read about as often as before.
static void testBlockedGroupAndTargets() {
  Scenario plan;
  plan.hours = 6;
  plan.regional = true;
  uint32_t targets = 0, lost = 0;
  // The memory runs out at different moments, also right after a summary.
  for (uint32_t from = 0; from < 16 * kMinuteMs; from += 2000) {
    plan.lowMemoryFromMs = kHourMs + from;
    plan.lowMemoryForMs = 20 * kMinuteMs;
    const Panel p = play(plan);
    if (p.targets.worstWait(p.start, p.now) > targets) targets = p.targets.worstWait(p.start, p.now);
    if (p.groupsLostMax > lost) lost = p.groupsLostMax;
  }
  std::printf("region, low memory: groups lost %u, targets %u s\n", unsigned(lost),
              unsigned(targets / 1000));
  check("low memory hit a waiting group in some of the plays", lost > 0);
  check("a group that cannot start holds the targets back for 30 s at most",
        targets <= kTargetsPollMs + 30000UL);
}

// Every second group request fails although it started in time. The panel
// then waits 5 minutes and begins again with a summary, as without the
// targets, and the failures give the targets no longer pauses.
static void testFailedGroupAndTargets() {
  Scenario plan;
  plan.hours = 12;
  plan.regional = true;
  plan.groupFailEvery = 2;
  uint32_t schedule = 0, targets = 0, late = 0;
  bool counted = true;
  for (plan.targetsTakesMs = 1000; plan.targetsTakesMs <= 4000; plan.targetsTakesMs += 250) {
    const Panel p = play(plan);
    if (p.power.worstWait(p.start, p.now) > schedule) schedule = p.power.worstWait(p.start, p.now);
    if (p.targets.worstWait(p.start, p.now) > targets) targets = p.targets.worstWait(p.start, p.now);
    if (p.alertLateMax > late) late = p.alertLateMax;
    counted = counted && p.groupsStarted > 0 && p.groupsGood == (p.groupsStarted + 1) / 2;
  }
  std::printf("region, every second group fails: schedule %u s, targets %u s, alert late %u ms\n",
              unsigned(schedule / 1000), unsigned(targets / 1000), unsigned(late));
  check("half of the started group requests brought a schedule", counted);
  // Between two good schedules are two updates here, each with its slack.
  // In this model it is 21 minutes in a city too, without the targets.
  check("a failed group: a good schedule 5 minutes later (3 minutes of slack each)",
        schedule <= 26 * kMinuteMs);
  check("a failed group: the targets wait for one more alert check at most",
        targets <= kTargetsPollMs + 30000UL);
  check("a failed group: alert checks stay within the slack", late <= kPowerAlertSlackMs);
}

// millis() starts again from 0 after 49.7 days. Here that happens at every
// second of the first schedule updates, also between a summary and its
// group. The play must be the same as one without it.
static void testCounterWrapAtAnyMoment() {
  Scenario plan;
  plan.hours = 1;
  plan.regional = true;
  plan.startAt = 0;   // no wrap in this play
  const Panel usual = play(plan);
  bool same = true;
  for (uint32_t wrapMs = 1000; wrapMs <= 20 * kMinuteMs; wrapMs += 1000) {
    plan.startAt = 0U - wrapMs;
    const Panel p = play(plan);
    same = same && p.groupsStarted == usual.groupsStarted &&
           p.groupsGood == usual.groupsGood && p.groupsLostMax == usual.groupsLostMax &&
           p.groupLatestMs == usual.groupLatestMs && p.alertGood == usual.alertGood &&
           p.power.worstGap == usual.power.worstGap &&
           p.targets.worstGap == usual.targets.worstGap && p.alertLateMax == usual.alertLateMax;
  }
  check("a group starts within 15 s of its summary",
        usual.groupsStarted > 1 && usual.groupLatestMs < 15000UL);
  check("the wrap of millis() at any moment changes nothing", same);
}

// The same region with a bad link: every request of the region and of
// the optional sources is as slow as its time limit lets it be, and a
// quarter of them fail.
static void testRegionalSlowAndFailing() {
  Scenario plan;
  plan.hours = 72;
  plan.regional = true;
  plan.requestTakesMs = kSlowRequestMs;
  plan.targetsTakesMs = kTargetsWorstMs;
  plan.failPercent = 25;
  const Panel p = play(plan);
  std::printf("region, bad link, 72 h: schedule %u s, targets %u s, Shelly %u s, "
              "alert late %u ms\n",
              unsigned(p.power.worstWait(p.start, p.now) / 1000),
              unsigned(p.targets.worstWait(p.start, p.now) / 1000),
              unsigned(p.shelly.worstWait(p.start, p.now) / 1000), unsigned(p.alertLateMax));
  check("region, bad link: alert checks stay within the slack",
        p.alertLateMax <= kPowerAlertSlackMs);
  // A failed check for new firmware is tried again an hour later, so two
  // failures in a row already take two hours.
  check("region, bad link: every source recovers (two hours of slack)",
        allUpdated(p, 2 * kHourMs));
  // Several failures in a row, each followed by a pause of three minutes.
  check("region, bad link: the targets come back within half an hour",
        p.targets.worstWait(p.start, p.now) <= 30 * kMinuteMs);
  // The targets, the weather and the schedule group can each take one
  // free time before the Shelly, so its reading may pass the minute after
  // which the voltage screen calls it old. "No power" is not decided by
  // that: it needs failed Shelly requests in a row (MainsWatch).
  check("region, bad link: the Shelly is asked again within 90 s",
        p.shelly.answered && p.shelly.worstWait(p.start, p.now) < 90000UL);
}

int main() {
  testRules();
  testLongAlert(24);
  testLongAlert(72);
  testSlowServers();
  testFailingRequests();
  testLowMemory();
  testAlertServerDown();
  testAlertServerDownForDays();
  testAlertTrouble();
  testStartWithoutAlertState();
  testStartDuringAlert();
  testAlertMap();
  testMapKinds();
  testAlertMapManyLengths();
  testRegionalAlertForDays();
  testTargetsLeaveTheGroupItsTurn();
  testBlockedGroupAndTargets();
  testFailedGroupAndTargets();
  testCounterWrapAtAnyMoment();
  testRegionalSlowAndFailing();
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
