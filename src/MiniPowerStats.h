#pragma once
// Totals of the mains for the layout "Statistics" of the Power screen: how
// long there was no power on each of the last 7 days, and in 30 days.
//
// They are counted from the records of the event history (MiniEventLog.h),
// by its rules: a state holds until the next record, but at most
// kEventHoldSec, and nothing is known before a start or after a stop. Time
// that is not known is left out, never counted as "no power".
//
// The settings page counts the same way (statsCount in webui.html).
// Plain code, tested on a computer (tests/test_power_stats.cpp).
#include <stdint.h>
#include <time.h>
#include "MiniEventLog.h"

// A build with -D USP_MINI_POWER_STATS=0 has no such layout and no card for
// it on the settings page. The totals need the history and the Power screen.
#ifndef USP_MINI_POWER_STATS
#define USP_MINI_POWER_STATS 1
#endif
#if !USP_MINI_HISTORY || (defined(USP_MINI_POWER) && !USP_MINI_POWER)
#undef USP_MINI_POWER_STATS
#define USP_MINI_POWER_STATS 0
#endif

namespace uspmini {

constexpr int kStatsDays = 7;     // days with a bar of their own
constexpr int kStatsPeriod = 30;  // days of the long total, today included

/** Seconds with and without power in some time. */
struct MainsTime {
  uint32_t on = 0;
  uint32_t off = 0;
  bool known() const { return on || off; }
};

/** What the screen shows. */
struct PowerStats {
  MainsTime days[kStatsDays];  // [0] is today
  MainsTime period;            // the last kStatsPeriod days
};

/** The moments between which the time is counted, Unix seconds. */
struct StatsBounds {
  uint32_t now;
  uint32_t days[kStatsDays];  // midnight at which each day began
  uint32_t period;            // midnight at which the long total began
};

/**
 * The midnight that began the day `daysAgo` days before `now`, by the
 * panel's time zone. mktime() knows the days when the clocks change.
 */
inline uint32_t dayStart(time_t now, int daysAgo) {
  struct tm day;
  localtime_r(&now, &day);
  day.tm_hour = day.tm_min = day.tm_sec = 0;
  day.tm_mday -= daysAgo;
  day.tm_isdst = -1;   // not known: mktime() looks it up
  return uint32_t(mktime(&day));
}

/** All bounds for the time `now`. */
inline StatsBounds statsBounds(time_t now) {
  StatsBounds bounds;
  bounds.now = uint32_t(now);
  for (int i = 0; i < kStatsDays; ++i) bounds.days[i] = dayStart(now, i);
  bounds.period = dayStart(now, kStatsPeriod - 1);
  return bounds;
}

/** Counts the totals: add() for each record, the oldest first, then finish(). */
class StatsCounter {
 public:
  explicit StatsCounter(const StatsBounds& bounds) : bounds_(bounds) {}

  /** The next record of the history. A damaged one is left out. */
  void add(const EventRecord& record) {
    if (record.check != eventCheck(record)) return;
    const EventKind kind = EventKind(record.kind);
    if (kind != EventKind::Start) close(record.at);
    holds_ = kind == EventKind::Change || kind == EventKind::Check;
    from_ = record.at;
    mains_ = Mains(record.state & 3);
  }

  /** The last record holds until now. */
  const PowerStats& finish() {
    close(bounds_.now);
    holds_ = false;
    return stats_;
  }

 private:
  // The state of the last record ended at `to`.
  void close(uint32_t to) {
    if (!holds_ || mains_ == Mains::Unknown || to <= from_) return;
    if (to - from_ > kEventHoldSec) to = from_ + kEventHoldSec;
    uint32_t end = bounds_.now;
    for (int i = 0; i < kStatsDays; ++i) {
      count(stats_.days[i], bounds_.days[i], end, to);
      end = bounds_.days[i];
    }
    count(stats_.period, bounds_.period, bounds_.now, to);
  }

  // Adds the part of from_..to that lies in begin..end.
  void count(MainsTime& time, uint32_t begin, uint32_t end, uint32_t to) const {
    if (begin < from_) begin = from_;
    if (end > to) end = to;
    if (end > begin) (mains_ == Mains::On ? time.on : time.off) += end - begin;
  }

  const StatsBounds bounds_;
  PowerStats stats_;
  uint32_t from_ = 0;              // time of the last record
  Mains mains_ = Mains::Unknown;   // its state
  bool holds_ = false;             // the state holds after that record
};

}  // namespace uspmini
