#pragma once
// The history of events on the panel: gives the present state to the
// EventLog and puts its records into the flash. What is written and when:
// MiniEventLog.h. For users: docs/EVENT_HISTORY.md.
#include <stddef.h>
#include <stdint.h>
#include "MiniEventLog.h"
#include "MiniPowerStats.h"

struct Settings;

namespace uspmini {
#if USP_MINI_HISTORY

/** The history. One object for the whole firmware (miniHistory below). */
class MiniHistory {
 public:
  /** One step, called from the main loop. Does nothing while switched off. */
  void service(const Settings& settings);

  /** The panel restarts in a moment: write that nothing is watched now. */
  void beforeRestart();

  /**
   * Read a part of the history, whole records only (EventRecord).
   *
   * @param old  true: the older file, false: the newer one.
   * @param from number of the first record, counted from 0.
   * @return bytes put into `out`; 0 past the end.
   */
  size_t read(bool old, uint32_t from, uint8_t* out, size_t size) const;

  /** Delete the whole history. */
  void clear();

  /** How many times the flash refused a record since the start. */
  uint16_t failures() const { return failures_; }

#if USP_MINI_POWER_STATS
  /** Totals of the mains; counted only while the Power screen shows them. */
  const PowerStats& stats() const;
#endif

 private:
  void save();
#if USP_MINI_POWER_STATS
  void countStats();

  PowerStats stats_;
  uint32_t statsAt_ = 0;     // millis() of the last count
  bool statsReady_ = false;  // stats_ has all records
#endif

  EventLog log_;
  uint32_t failedAt_ = 0;    // millis() of the last failed write
  uint16_t failures_ = 0;
  bool failed_ = false;      // the last write failed
  bool on_ = false;          // the setting, as seen by the last service()
};
extern MiniHistory miniHistory;

#endif  // USP_MINI_HISTORY
}  // namespace uspmini
