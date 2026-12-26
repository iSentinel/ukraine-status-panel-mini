// Test of the timer (src/MiniTimer.h): the request, the count of rounds
// and breaks, the end, and a screen asked for while it runs.
//
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_timer.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "../src/MiniTimer.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* name, bool ok) {
  if (!ok) std::printf("FAIL %s\n", name);
  failed += !ok;
}

static bool reads(const char* work, const char* rest, const char* rounds) {
  TimerPlan plan;
  return readTimerPlan(work, rest, rounds, plan);
}

static void requests() {
  TimerPlan plan;
  check("a usual timer", readTimerPlan("10", "", "", plan) && plan.work == 10 &&
        plan.rounds == 1 && plan.rest == kTimerRest);
  check("rounds", readTimerPlan("25", "7", "4", plan) && plan.work == 25 &&
        plan.rest == 7 && plan.rounds == 4);
  check("stop", readTimerPlan("0", "", "", plan) && plan.work == 0);
  check("largest", reads("180", "60", "8"));
  check("too large", !reads("181", "", "") && !reads("10", "61", "") && !reads("10", "", "9"));
  check("a break and a round are not 0", !reads("10", "0", "") && !reads("10", "", "0"));
  for (const char* bad : {"", "-1", "1.5", "10m", " 5", "0010", "4294967297"})
    check(bad, !reads(bad, "", ""));
  check("not digits elsewhere", !reads("10", "x", "") && !reads("10", "", "x"));
}

/** True when the timer at `now` is in `phase` of `round` with `left` seconds. */
static bool is(PanelTimer& t, uint32_t now, TimerPhase phase, int round, int left) {
  const TimerView v = t.view(now);
  return v.phase == phase && v.round == round && v.left == left;
}

static void rounds(uint32_t start) {
  PanelTimer t;
  check("off at first", t.view(start).phase == TimerPhase::Off);
  t.start(start, {25, 5, 2});
  const auto at = [start](uint32_t sec) { return start + sec * 1000u; };
  check("begins with the whole time", is(t, at(0), TimerPhase::Work, 1, 1500));
  check("last second of work", is(t, at(1499) + 999, TimerPhase::Work, 1, 1));
  check("break", is(t, at(1500), TimerPhase::Rest, 1, 300));
  check("second round", is(t, at(1800), TimerPhase::Work, 2, 1500));
  check("no break after the last round", is(t, at(3300), TimerPhase::Done, 2, 0));
  check("time is up for a minute", t.view(at(3359)).phase == TimerPhase::Done);
  check("then off", t.view(at(3360)).phase == TimerPhase::Off);
  check("and it stays off", t.view(start).phase == TimerPhase::Off);
  t.start(start, {1, 5, 1});
  t.start(at(30), {});
  check("stopped", t.view(at(30)).phase == TimerPhase::Off);
}

static void largest() {
  PanelTimer t;
  t.start(0, {kTimerMaxWork, kTimerMaxRest, kTimerMaxRounds});
  const TimerView v = t.view(0);
  check("three hours fit", v.left == 10800 && v.total == 10800);
  const uint32_t end = (180u * 8 + 60u * 7) * 60;
  check("the longest timer counts to its end", is(t, (end - 1) * 1000u, TimerPhase::Work, 8, 1));
  check("and ends", t.view(end * 1000u).phase == TimerPhase::Done);
}

static void otherScreens() {
  PanelTimer t;
  check("nothing to show", !t.shown(0, t.view(0)));
  t.start(0, {1, 5, 1});
  check("shown", t.shown(0, t.view(0)));
  t.giveWay(10000, 15);
  check("another screen has its turn", !t.shown(24999, t.view(24999)));
  check("then the timer is back", t.shown(25000, t.view(25000)));
  t.giveWay(55000, 300);
  check("time is up does not wait", t.shown(60000, t.view(60000)));
  t.start(61000, {1, 5, 1});
  check("a new timer is shown at once", t.shown(61000, t.view(61000)));
}

static void texts() {
  char text[8];
  const auto is = [&text](uint16_t left, const char* want) {
    timerText(text, left);
    return !std::strcmp(text, want);
  };
  check("text", is(1, "00:01") && is(3599, "59:59") && is(3600, "1:00:00") && is(10800, "3:00:00"));
  TimerView a, b;
  a.phase = b.phase = TimerPhase::Work;
  a.left = 3600;
  b.left = 3599;
  check("another size of digits", a.drawKey() != b.drawKey());
  b = a;
  b.round = 8;
  check("another round", a.drawKey() != b.drawKey());
  check("names", !std::strcmp(timerPhaseName(TimerPhase::Off), "off") &&
        !std::strcmp(timerPhaseName(TimerPhase::Rest), "rest"));
}

int main() {
  requests();
  rounds(0);
  rounds(0xFFFFFFFFu - 1000000u);   // millis() starts again from 0 on the way
  largest();
  otherScreens();
  texts();
  std::printf("%d failed\n", failed);
  return failed ? 1 : 0;
}
