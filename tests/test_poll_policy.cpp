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
  uint8_t skips = 0;
  bool quick = true;
  for (int i = 0; i < kQuickAlertRetries; i++)
    quick = quick && alertRetryDelay(0, "TLS heap after trust", skips) == kQuickAlertRetryMs;
  check("a check skipped for memory is tried again soon", quick);
  check("after several skips in a row the usual error pause is back",
        alertRetryDelay(0, "TLS heap after trust", skips) == 30000UL &&
        alertRetryDelay(0, "TLS heap before trust", skips) == 30000UL);
  check("a good answer gives the usual pause and clears the count",
        alertRetryDelay(200, "", skips) == 10000UL && skips == 0);
  check("the next skip is tried again soon once more",
        alertRetryDelay(0, "TLS heap before trust", skips) == kQuickAlertRetryMs && skips == 1);
  check("another error clears the count too",
        alertRetryDelay(-1, "TLS connect failed", skips) == 30000UL && skips == 0);
  skips = 2;
  check("a refusal of the server keeps its 2 minutes",
        alertRetryDelay(429, "HTTP status", skips) == 120000UL && skips == 0);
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
    failBound = failBound && simulate(due, 16000).lateMax <= 16000 - kWeatherFitMs;
  }
  check("a usual weather download never makes an alert check late", onTime);
  check("the weather still starts within one alert cycle", weatherSoon);
  check("a slow weather download (9 s) makes the check at most 3 s late", slowBound);
  // A model only: 16 s is the sum of the handshake and HTTP timeouts, not
  // a proven limit for a whole request on the device.
  check("in the model a 16 s weather download makes it at most 10 s late",
        failBound);
  const WeatherRun quick = simulate(2000, 1700, kQuickAlertRetries);
  check("during the short 3 s alert pauses the weather waits, then it starts",
        quick.lateMax == 0 && quick.weatherStart > kQuickAlertRetries * 4500 &&
        quick.weatherStart < kQuickAlertRetries * 4500 + 11500);
}

// Model two due cities during a sustained alert, with the same network
// gap and weather admission window as MiniClient::service().
static void testTwoCitiesDuringAlert() {
  uint32_t alertAt=0, doneAt=0, next[2]={0,0};
  unsigned reads[2]={0,0}, alerts=0;
  uint32_t late=0;
  for(uint32_t now=0;now<3600000;) {
    const bool due=alertCheckDue(true,alerts!=0,now,alertAt,10000);
    if(due) {
      if(alerts && alertLateMs(now,alertAt,10000)>late)
        late=alertLateMs(now,alertAt,10000);
      ++alerts;
      now+=1500;
      alertAt=doneAt=now;
      continue;
    }
    if(!networkGapHolds(false,true,now,doneAt) &&
       fitsBeforeCheck(now,alertAt,10000,kWeatherFitMs)) {
      const int city=now>=next[0]?0:now>=next[1]?1:-1;
      if(city>=0) {
        ++reads[city];
        now+=1700;
        doneAt=now;
        next[city]=now+900000;
        continue;
      }
    }
    now+=10;
  }
  check("both cities refresh four times during a one-hour alert model",
        reads[0]==4 && reads[1]==4);
  check("two-city model keeps alert checks on time",alerts>300 && late==0);
}

static void testAlertBackgroundMask() {
  constexpr uint8_t all=126, bounded=28;
  AlertState state;
  check("unknown alert blocks optional feeds",alertBackgroundMask(state.state(0),all,bounded)==0);
  state.accept(true,100);
  check("active alert permits bounded feeds only",alertBackgroundMask(state.state(100),all,bounded)==bounded);
  check("stale active alert blocks optional feeds",alertBackgroundMask(state.state(30100),all,bounded)==0);
  state.accept(false,30200);
  check("clear alert restores all due feeds",alertBackgroundMask(state.state(30200),all,bounded)==all);
  check("offline blocks optional feeds",alertBackgroundMask(state.state(30201,false),all,bounded)==0);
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

int main() {
  testWeatherFreshness();
  testBackgroundTurns();
  testAlertBackgroundMask();
  testWeatherTiming();
  testTwoCitiesDuringAlert();
  testAlertBeforeWeather();
  testNetworkGap();
  testAllocRetry();
  testWeather2Gap();
  testUsualPauses();
  testMemorySkips();
  testAlertLate();
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
