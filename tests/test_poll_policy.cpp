// Pauses between requests (src/MiniPollPolicy.h).
// Build: g++ -std=c++17 -I src tests/test_poll_policy.cpp
#include <cstdio>
#include "MiniPollPolicy.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

static void testUsualPauses() {
  check("alert: 10 s after a good answer, 30 s after an error",
        retryDelay(200, true, true) == 10000UL && retryDelay(-1, true, false) == 30000UL);
  check("a refusal of the server (403, 429): 2 minutes",
        retryDelay(403, true, false) == 120000UL && retryDelay(429, false, false) == 120000UL);
  check("other data: 15 minutes, or 1 minute after an error",
        retryDelay(200, false, true) == 900000UL && retryDelay(500, false, false) == 60000UL);
}

static void testMemorySkips() {
  check("the two memory reasons are known, other errors are not",
        skippedForMemory("TLS heap before trust") && skippedForMemory("TLS heap after trust") &&
        !skippedForMemory("") && !skippedForMemory("TLS connect failed") &&
        !skippedForMemory(nullptr));
  AlertRetry retry;
  bool quick = true;
  for (int i = 0; i < kQuickAlertRetries; i++)
    quick = quick && alertRetryDelay(0, "TLS heap after trust", retry) == kQuickAlertRetryMs;
  check("a check skipped for memory is tried again soon", quick);
  check("after several skips in a row the usual error pause is back",
        alertRetryDelay(0, "TLS heap after trust", retry) == 30000UL &&
        alertRetryDelay(0, "TLS heap before trust", retry) == 30000UL);
  check("a good answer gives the usual pause and clears the count",
        alertRetryDelay(200, "", retry) == 10000UL && retry.skips == 0);
  check("the next skip is tried again soon once more",
        alertRetryDelay(0, "TLS heap before trust", retry) == kQuickAlertRetryMs && retry.skips == 1);
  check("another error clears the count too",
        alertRetryDelay(-1, "TLS connect failed", retry) == kFirstAlertErrorMs && retry.skips == 0);
  retry.skips = 2;
  check("a refusal of the server keeps its 2 minutes",
        alertRetryDelay(429, "HTTP status", retry) == 120000UL && retry.skips == 0);
}

// One lost answer must not turn the screen to "state unknown": the next good
// answer has to come before the last one is 30 s old.
static void testAlertErrors() {
  AlertRetry retry;
  const auto fail = [&retry] { return alertRetryDelay(-1, "TLS connect failed", retry); };
  check("failed checks: 5, 10, 20 s, then 30 s for good",
        fail() == 5000UL && fail() == 10000UL && fail() == 20000UL &&
        fail() == 30000UL && fail() == 30000UL);
  check("a check skipped for memory does not start the pauses over",
        alertRetryDelay(0, "TLS heap after trust", retry) == kQuickAlertRetryMs &&
        fail() == 30000UL);
  check("a refusal in between keeps 2 minutes and the pauses go on",
        alertRetryDelay(403, "HTTP status", retry) == 120000UL && fail() == 30000UL);
  const auto good = [&retry](int times) {
    uint32_t pause = 0;
    while (times-- > 0) pause = alertRetryDelay(200, "", retry);
    return pause;
  };
  check("a server that fails every now and then keeps the usual 30 s",
        good(1) == 10000UL && fail() == 30000UL && good(kSteadyAnswers - 1) == 10000UL &&
        fail() == 30000UL);
  check("after steady good answers the first pause is short again",
        good(kSteadyAnswers) == 10000UL && fail() == 5000UL && fail() == 10000UL);

  // Good answer, one failed check that takes `failMs`, good answer.
  const auto goodGap = [](uint32_t failMs) {
    const uint32_t answerMs = 1500;
    AlertRetry one;
    return alertRetryDelay(200, "", one) + failMs +
           alertRetryDelay(-1, "TLS connect failed", one) + answerMs;
  };
  check("one failed check of up to 13 s leaves the alert state known",
        goodGap(200) < AlertState::kFreshMs && goodGap(13000) < AlertState::kFreshMs);
}

// A silent weather server must not stop the screen every minute.
static void testWeatherErrors() {
  uint8_t errors = 0;
  const auto fail = [&errors](int status) {
    return weatherRetryDelay(status, "HTTP status", errors);
  };
  check("weather: 1, 2 and then 5 minutes after failed requests",
        fail(500) == 60000UL && fail(-1) == 120000UL && fail(-1) == 300000UL &&
        fail(-1) == 300000UL);
  check("weather: a request not sent for lack of memory waits a minute and is not counted",
        weatherRetryDelay(0, "TLS heap after trust", errors) == 60000UL && errors == 3);
  check("weather: a good answer gives 15 minutes and clears the count",
        weatherRetryDelay(200, "", errors) == 900000UL && errors == 0);
  check("weather: a refusal waits 2 minutes at least",
        fail(429) == 120000UL && fail(429) == 120000UL && fail(429) == 300000UL);
}

static void testAlertLate() {
  check("a check on time or early is not late",
        alertLateMs(20000, 10000, 10000) == 0 && alertLateMs(15000, 10000, 10000) == 0);
  check("a check held by a 9 s request is 9 s late",
        alertLateMs(29000, 10000, 10000) == 9000);
  check("the millis() counter wrapping around does not matter",
        alertLateMs(4000, 0xFFFFF000UL, 3000) == 5096);
}

static void testAllocRetry() {
  check("the first try for memory is made at once", allocRetryDue(false, 5, 0));
  check("after a failed try nothing is asked for a minute",
        !allocRetryDue(true, 1000, 1000) && !allocRetryDue(true, 60999, 1000));
  check("a minute later memory is asked for again", allocRetryDue(true, 61000, 1000));
  check("the millis() counter wrapping around does not matter",
        !allocRetryDue(true, 100, 0xFFFFFF00UL) && allocRetryDue(true, 60000, 0xFFFFFF00UL));
}

// Found on a panel: switching the screen of the second place off and on
// 50 times started 49 forecast requests, one per switch.
static void testWeather2Gap() {
  check("the first request for the second place is not held back",
        pauseOver(false, 5, 0, kWeather2GapMs));
  check("switching the screen on again 12 s after a request starts no new one",
        !pauseOver(true, 13000, 1000, kWeather2GapMs));
  check("no new request just before a minute is over",
        !pauseOver(true, 60999, 1000, kWeather2GapMs));
  check("a minute after the last request the next one may start",
        pauseOver(true, 61000, 1000, kWeather2GapMs));
  check("the gap survives the millis() counter wrapping around",
        !pauseOver(true, 100, 0xFFFFFF00UL, kWeather2GapMs) &&
        pauseOver(true, 60000, 0xFFFFFF00UL, kWeather2GapMs));
}

// Found on the Ultra (#110): the next alert check was due at 37.0 s. A
// weather download started at 35.8 s and ended at 37.5 s, and the pause
// after it kept the alert check waiting until 39.5 s (2.4 s late).
static void testAlertBeforeWeather() {
  const uint32_t alertAt = 27000, alertDelay = 10000;   // next check at 37.0 s
  check("no alert check is due before its time",
        !alertCheckDue(true, true, 36999, alertAt, alertDelay));
  check("an alert check is due on time, and at once after the start",
        alertCheckDue(true, true, 37000, alertAt, alertDelay) &&
        alertCheckDue(true, false, 5, alertAt, alertDelay));
  check("no alert check is due when alerts are off",
        !alertCheckDue(false, false, 37000, alertAt, alertDelay));
  check("a weather download does not start 1.2 s before the alert check",
        !fitsBeforeCheck(35800, alertAt, alertDelay, kWeatherFitMs));
  check("a weather download starts right after the alert check and its pause",
        fitsBeforeCheck(alertAt + kNetworkGapMs, alertAt, alertDelay, kWeatherFitMs));
  check("there is just enough time 6 s before the alert check, not less",
        fitsBeforeCheck(31000, alertAt, alertDelay, kWeatherFitMs) &&
        !fitsBeforeCheck(31001, alertAt, alertDelay, kWeatherFitMs));
  check("nothing fits once the alert check is due or late",
        !fitsBeforeCheck(37000, alertAt, alertDelay, 0) &&
        !fitsBeforeCheck(39500, alertAt, alertDelay, 0));
  check("the time before the alert check survives the millis() wrap",
        fitsBeforeCheck(1000, 0xFFFFFF00UL, alertDelay, kWeatherFitMs) &&
        !fitsBeforeCheck(5000, 0xFFFFFF00UL, alertDelay, kWeatherFitMs));
}

// The pause after a download holds other requests back, but not a due
// alert check (#110).
static void testNetworkGap() {
  const uint32_t doneAt = 37500;   // a download ended at 37.5 s
  check("the pause holds a request back for 2 s after a download",
        networkGapHolds(false, true, 37501, doneAt) &&
        networkGapHolds(false, true, 39499, doneAt));
  check("after the pause the next request may start",
        !networkGapHolds(false, true, 39500, doneAt));
  check("a due alert check does not wait for the pause",
        !networkGapHolds(true, true, 37501, doneAt));
  check("before the first download there is no pause",
        !networkGapHolds(false, false, 0, 0));
  check("the pause survives the millis() wrap",
        networkGapHolds(false, true, 100, 0xFFFFFF00UL) &&
        !networkGapHolds(false, true, 2000, 0xFFFFFF00UL));
}

// A small model of the order in MiniClient::service(): a due alert check
// first, then the weather. It uses the same rules as the panel and moves
// time on in 10 ms steps. `quick` alert checks get the short 3 s pause
// (kQuickAlertRetryMs) before the usual 10 s pause is back.
struct WeatherRun {
  uint32_t lateMax = 0;        // the latest an alert check started, ms
  uint32_t weatherStart = 0;   // when the weather download started (0: never)
};
static WeatherRun simulate(uint32_t weatherDueAt, uint32_t weatherMs, int quick = 0) {
  const uint32_t alertMs = 1500, endMs = 120000;
  WeatherRun run;
  bool alertTried = false, netTried = false;
  uint32_t alertAt = 0, alertDelay = 0, doneAt = 0;
  for (uint32_t t = 0; t < endMs;) {
    const bool due = alertCheckDue(true, alertTried, t, alertAt, alertDelay);
    if (!networkGapHolds(due, netTried, t, doneAt) && due) {
      if (alertTried && alertLateMs(t, alertAt, alertDelay) > run.lateMax)
        run.lateMax = alertLateMs(t, alertAt, alertDelay);
      t += alertMs;
      alertTried = netTried = true;
      alertAt = doneAt = t;
      alertDelay = quick-- > 0 ? kQuickAlertRetryMs : 10000;
    } else if (!networkGapHolds(due, netTried, t, doneAt) && !run.weatherStart &&
               t >= weatherDueAt && fitsBeforeCheck(t, alertAt, alertDelay, kWeatherFitMs)) {
      run.weatherStart = t;
      t += weatherMs;
      doneAt = t;
    } else {
      t += 10;
    }
  }
  return run;
}

// How late alert checks start and how soon the weather still comes, for a
// weather download that becomes due at any moment of the 10 s cycle.
static void testWeatherTiming() {
  bool onTime = true, weatherSoon = true, slowBound = true, failBound = true;
  for (uint32_t due = 20000; due < 32000; due += 100) {
    const WeatherRun usual = simulate(due, 1700);   // measured on the Ultra (#110)
    onTime = onTime && usual.lateMax == 0;
    weatherSoon = weatherSoon && usual.weatherStart >= due &&
                  usual.weatherStart - due <= 11500 + 10;   // one cycle at most
    slowBound = slowBound && simulate(due, 9000).lateMax <= 9000 - kWeatherFitMs;
    failBound = failBound && simulate(due, 10000).lateMax <= 10000 - kWeatherFitMs;
  }
  check("a usual weather download never makes an alert check late", onTime);
  check("the weather still starts within one alert cycle", weatherSoon);
  check("a slow weather download (9 s) makes the check at most 3 s late", slowBound);
  // A model only: 10 s is the sum of the handshake and HTTP timeouts, not
  // a proven limit for a whole request on the device.
  check("in the model a 10 s weather download makes it at most 4 s late",
        failBound);
  const WeatherRun quick = simulate(2000, 1700, kQuickAlertRetries);
  check("during the short 3 s alert pauses the weather waits, then it starts",
        quick.lateMax == 0 && quick.weatherStart > kQuickAlertRetries * 4500 &&
        quick.weatherStart < kQuickAlertRetries * 4500 + 11500);
}

static void testBackgroundTurns() {
  uint8_t first=4;
  check("idle turn preserves the next source",nextBackground(0,first)==0&&first==4);
  bool fair=true;
  // Every nonempty combination of the seven optional feeds, from each
  // possible cursor, must serve all due feeds before repeating any.
  for(unsigned mask=1;mask<128;++mask){
    for(unsigned bit=0;bit<=7;++bit){
      first=uint8_t(1u<<bit);
      unsigned seen=0;
      for(unsigned turn=0;turn<7&&seen!=mask;++turn){
        const auto chosen=nextBackground(uint8_t(mask),first);
        if(!chosen||(chosen&(chosen-1))||!(chosen&mask)||(chosen&seen))fair=false;
        seen|=chosen;
      }
      if(seen!=mask)fair=false;
    }
  }
  check("all due feeds get one turn before repetition",fair);
  first=1;
  check("a recurring first feed cannot displace a newly due one",
        nextBackground(1,first)==1&&nextBackground(65,first)==64&&
        nextBackground(5,first)==1&&nextBackground(4,first)==4);
}

static void testWeatherFreshness() {
  bool expired=false;
  const uint32_t good=0xfffff000UL;
  check("unseen weather is not fresh", !weatherSampleFresh(false,expired,good,good));
  check("weather remains fresh across rollover", weatherSampleFresh(true,expired,good+10000u,good));
  check("weather is fresh just before expiry", weatherSampleFresh(true,expired,good+kWeatherFreshMs-1u,good));
  check("weather expires at 45 minutes", !weatherSampleFresh(true,expired,good+kWeatherFreshMs,good));
  check("expired weather stays stale after another rollover", !weatherSampleFresh(true,expired,good+1u,good));
  expired=false;
  check("successful refresh clears expiry", weatherSampleFresh(true,expired,good+1u,good+1u));
}

// The age of old data that stays on the screen (heldDataTime()).
static void testHeldDataTime() {
  const uint32_t at = 5000;
  check("young data: its time is not moved", heldDataTime(at + 3600000UL, at) == at);
  check("just under the largest age: not moved",
        heldDataTime(at + kDataAgeCapMs - 1, at) == at);
  // The service loop calls it in every pass, so the age never gets past
  // the largest value and cannot start again when millis() wraps.
  uint32_t held = at;
  bool everSmall = false;
  for (uint32_t step = 1; step <= 40; ++step) {
    const uint32_t now = at + step * 0x10000000UL;   // 40 steps: 2.5 wraps
    held = heldDataTime(now, held);
    if (step >= 8 && uint32_t(now - held) != kDataAgeCapMs) everSmall = true;
  }
  check("data older than the largest age keeps that age across millis() wraps", !everSmall);
}

// The age of an answer: "Age" in whole seconds, "X-Snapshot-Age" with a fraction.
static void testAnswerAge() {
  check("age: at the limit", ageAcceptable("60", 60) && ageAcceptable("60.9", 60, true));
  check("age: too old", !ageAcceptable("61", 60) && !ageAcceptable("61.0", 60, true));
  check("age: a fraction", ageAcceptable("0.129", 60, true) && ageAcceptable("12", 60, true));
  check("age: a fraction only where it is expected", !ageAcceptable("0.129", 60));
  bool damaged = false;
  const char* const texts[] = {"1.invalid", "15.", "0.0.1", "1.23e3", "1.5 ", ".5", "", "."};
  for (const char* value : texts)
    damaged |= ageAcceptable(value, 60, true) || ageAcceptable(value, 60);
  check("age: damaged text after the dot", !damaged);
  check("age: not a number", !ageAcceptable("", 60) && !ageAcceptable(".5", 60) &&
                             !ageAcceptable("-1", 60) && !ageAcceptable("1e3", 60));
}

int main() {
  testHeldDataTime();
  testWeatherFreshness();
  testBackgroundTurns();
  testWeatherTiming();
  testAlertBeforeWeather();
  testNetworkGap();
  testAllocRetry();
  testWeather2Gap();
  testUsualPauses();
  testMemorySkips();
  testAlertErrors();
  testWeatherErrors();
  testAlertLate();
  testAnswerAge();
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
