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

/**
 * Minutes with and without power in some time. 30 days are 43 200 minutes,
 * so two bytes are enough for each.
 */
struct MainsTime {
  uint16_t on = 0;
  uint16_t off = 0;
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

/**
 * Counts the totals: add() for each record, the oldest first, then finish().
 * All calls of one count get the same bounds. They are not kept here, as
 * statsBounds() finds them again at any time.
 */
class StatsCounter {
 public:
  /** The next record of the history. A damaged one is left out. */
  void add(const EventRecord& record, const StatsBounds& bounds) {
    if (record.check != eventCheck(record)) return;
    const EventKind kind = EventKind(record.kind);
    if (kind != EventKind::Start) close(record.at, bounds);
    holds_ = kind == EventKind::Change || kind == EventKind::Check;
    from_ = record.at;
    mains_ = Mains(record.state & 3);
  }

  /** The last record holds until now. */
  const PowerStats& finish(const StatsBounds& bounds) {
    close(bounds.now, bounds);
    holds_ = false;
    return stats_;
  }

 private:
  // The state of the last record ended at `to`.
  void close(uint32_t to, const StatsBounds& bounds) {
    if (!holds_ || mains_ == Mains::Unknown || to <= from_) return;
    if (to - from_ > kEventHoldSec) to = from_ + kEventHoldSec;
    uint32_t end = bounds.now;
    for (int i = 0; i < kStatsDays; ++i) {
      count(stats_.days[i], bounds.days[i], end, to);
      end = bounds.days[i];
    }
    count(stats_.period, bounds.period, bounds.now, to);
  }

  // Adds the part of from_..to that lies in begin..end. Both ends are cut to
  // whole minutes of the clock, not the length: so many short parts one
  // after another still add up to the right time.
  void count(MainsTime& time, uint32_t begin, uint32_t end, uint32_t to) const {
    if (begin < from_) begin = from_;
    if (end > to) end = to;
    if (end > begin) (mains_ == Mains::On ? time.on : time.off) += end / 60 - begin / 60;
  }

  PowerStats stats_;
  uint32_t from_ = 0;              // time of the last record
  Mains mains_ = Mains::Unknown;   // its state
  bool holds_ = false;             // the state holds after that record
};

// Records read in one step(). A step opens one file and reads 512 bytes, so
// an alert check is never kept waiting for the whole history.
constexpr uint8_t kStatsPart = 64;
// Without new records the totals are counted again when the clock shows
// another ten minutes (12:10, 12:20...). Midnight is one of these moments.
constexpr uint32_t kStatsAgainSec = 600;

/**
 * Keeps the totals up to date, a small part of the history at a time. The
 * totals of the last full count stay on the screen until the next one is
 * ready.
 */
class StatsKeeper {
 public:
  const PowerStats& totals() const { return totals_; }
  /** Changes whenever totals() does. */
  uint8_t revision() const { return revision_; }

  /** The files may have moved: a count that is running begins again. */
  void interrupt() { counting_ = false; }

  /** The history has new records or lost old ones: count again from its beginning. */
  void changed() {
    interrupt();
    ready_ = false;
  }

  /** The history was deleted: the totals are gone at once. */
  void clear() {
    changed();
    publish(PowerStats());
  }

  /**
   * One small step, when there is something to do.
   *
   * @param epoch Unix time; it must be right.
   */
  template <class FileSystem>
  void step(FileSystem& fs, uint32_t epoch) {
    if (!counting_) {
      if (!due(epoch)) return;
      begin(epoch);
    }
    EventRecord part[kStatsPart];
    const size_t bytes = readEvents(fs, old_, from_, reinterpret_cast<uint8_t*>(part), sizeof part);
    const uint8_t count = uint8_t(bytes / sizeof(EventRecord));
    const StatsBounds bounds = statsBounds(time_t(now_));
    for (uint8_t i = 0; i < count; ++i) counter_.add(part[i], bounds);
    from_ += count;
    if (count == kStatsPart) return;
    from_ = 0;
    if (old_) {
      old_ = false;   // the older file is done, the newer one is next
      return;
    }
    counting_ = false;
    ready_ = true;
    publish(counter_.finish(bounds));
  }

 private:
  bool due(uint32_t epoch) const {
    return !ready_ || epoch / kStatsAgainSec != now_ / kStatsAgainSec;
  }

  void begin(uint32_t epoch) {
    now_ = epoch;
    counter_ = StatsCounter();
    ready_ = false;
    counting_ = true;
    old_ = true;
    from_ = 0;
  }

  void publish(const PowerStats& totals) {
    totals_ = totals;
    ++revision_;
  }

  StatsCounter counter_;     // the count that is running
  PowerStats totals_;        // the last full count
  uint32_t now_ = 0;         // Unix time at which the count began
  uint16_t from_ = 0;        // next record of the file
  uint8_t revision_ = 0;
  bool old_ = false;         // the older file is being read
  bool counting_ = false;    // a count is running
  bool ready_ = false;       // totals_ is the count of now_, with all records
};

}  // namespace uspmini
