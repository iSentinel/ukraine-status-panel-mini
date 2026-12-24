// MiniTimer.h - the timer screen (F19): a usual timer and a timer with
// rounds of work and breaks between them ("Pomodoro").
//
// The owner starts it from the web page or with POST /api/screen
// (docs/TIMER.md). While it runs, its screen stays on the panel. An alert
// always comes first; a screen the owner asks for is shown for one turn.
//
// One rule for both kinds: `rounds` times `work` minutes with a break of
// `rest` minutes between them. A usual timer has one round, so no breaks.
//
// The time is counted with millis(), not with the clock: setting the clock,
// a new time zone or a lost time server do not move it. The timer is kept
// only in memory: a restart of the panel ends it.
//
// Plain C++ without the chip: tested on a computer (tests/test_timer.cpp).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "MiniClockDigits.h"

// A build with -D USP_MINI_TIMER=0 has no timer.
#ifndef USP_MINI_TIMER
#define USP_MINI_TIMER 1
#endif

namespace uspmini {

constexpr uint8_t kTimerMaxWork = 180;   // minutes
constexpr uint8_t kTimerMaxRest = 60;    // minutes
constexpr uint8_t kTimerMaxRounds = 8;
constexpr uint8_t kTimerRest = 5;        // minutes, when the request names none
constexpr uint32_t kTimerDoneSec = 60;   // "time is up" stays this long

/** What to count. work == 0 asks to stop the timer. */
struct TimerPlan {
  uint8_t work = 0;     // minutes of one round
  uint8_t rest = kTimerRest;
  uint8_t rounds = 1;
};

/**
 * Read a whole number from 0 to `max` out of `text`: digits only, at most
 * three. An empty text leaves `out` as it is.
 *
 * @return false when the text is anything else.
 */
inline bool readTimerNumber(const char* text, uint8_t max, uint8_t& out) {
  if (!*text) return true;
  unsigned value = 0;
  for (size_t i = 0; text[i]; ++i) {
    if (i == 3 || text[i] < '0' || text[i] > '9') return false;
    value = value * 10 + unsigned(text[i] - '0');
  }
  if (value > max) return false;
  out = uint8_t(value);
  return true;
}

/**
 * Read a request: the minutes of a round, of a break and the number of
 * rounds, as texts. A break and a round cannot be 0.
 */
inline bool readTimerPlan(const char* work, const char* rest, const char* rounds,
                          TimerPlan& out) {
  return *work && readTimerNumber(work, kTimerMaxWork, out.work) &&
         readTimerNumber(rest, kTimerMaxRest, out.rest) && out.rest &&
         readTimerNumber(rounds, kTimerMaxRounds, out.rounds) && out.rounds;
}

enum class TimerPhase : uint8_t { Off = 0, Work, Rest, Done };

/** The timer at one moment. */
struct TimerView {
  uint16_t left = 0;    // seconds to the end of this round or break
  uint16_t total = 1;   // length of this round or break in seconds
  TimerPhase phase = TimerPhase::Off;
  uint8_t round = 1;    // 1 to `rounds`; a break has the number of the round before it
  uint8_t rounds = 1;
  /** Changes when the whole screen has to be drawn again. */
  uint8_t drawKey() const {
    return uint8_t(uint8_t(phase) | round << 2 | (left >= 3600) << 6);
  }
};

/** Name of the phase for the status page and other programs. */
inline const char* timerPhaseName(TimerPhase phase) {
  switch (phase) {
    case TimerPhase::Work: return "work";
    case TimerPhase::Rest: return "rest";
    case TimerPhase::Done: return "done";
    default: return "off";
  }
}

/** Time left as text: "09:58", or "1:09:58" from one hour on. */
inline void timerText(char (&out)[8], uint16_t left) {
  char* at = out;
  if (left >= 3600) {
    *at++ = char('0' + left / 3600);
    *at++ = ':';
  }
  writeClockPair(at, left / 60 % 60);
  at[2] = ':';
  writeClockPair(at + 3, left % 60);
}

/** The running timer. `now` is always millis(). */
class PanelTimer {
 public:
  /** Start counting `plan`, or stop when its work is 0. */
  void start(uint32_t now, const TimerPlan& plan) {
    plan_ = plan;
    startedAt_ = now;
    awaySec_ = 0;
  }
  /**
   * The state at `now`. Called on every pass of the main loop: "time is
   * up" switches the timer off by itself a minute later, long before
   * millis() starts again from 0 (about 49.7 days).
   */
  TimerView view(uint32_t now) {
    TimerView v;
    if (!plan_.work) return v;
    const uint32_t work = plan_.work * 60u, rest = plan_.rest * 60u;
    const uint32_t gone = (now - startedAt_) / 1000u;
    const uint32_t end = (work + rest) * plan_.rounds - rest;
    v.rounds = plan_.rounds;
    if (gone >= end) {
      v.round = plan_.rounds;
      v.phase = TimerPhase::Done;
      if (gone - end >= kTimerDoneSec) {
        plan_.work = 0;
        v.phase = TimerPhase::Off;
      }
      return v;
    }
    v.round = uint8_t(gone / (work + rest) + 1);
    const uint32_t part = gone % (work + rest);
    const bool working = part < work;
    v.phase = working ? TimerPhase::Work : TimerPhase::Rest;
    v.total = uint16_t(working ? work : rest);
    v.left = uint16_t(working ? work - part : work + rest - part);
    return v;
  }
  /** The owner asked for another screen: leave it alone for `sec` seconds. */
  void giveWay(uint32_t now, uint16_t sec) {
    awayAt_ = now;
    awaySec_ = sec;
  }
  /**
   * Whether the timer screen is shown at `now`, for the state `v` of
   * view(). "Time is up" does not wait for the screen asked for.
   */
  bool shown(uint32_t now, const TimerView& v) {
    if (awaySec_ && now - awayAt_ >= awaySec_ * 1000u) awaySec_ = 0;
    return v.phase == TimerPhase::Done || (v.phase != TimerPhase::Off && !awaySec_);
  }

 private:
  uint32_t startedAt_ = 0;
  uint32_t awayAt_ = 0;    // when another screen was asked for
  uint16_t awaySec_ = 0;   // how long that screen stays, 0: none
  TimerPlan plan_;
};

}  // namespace uspmini
