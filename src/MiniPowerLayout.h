#pragma once
// Layouts of the Power screen and the list of outages for the "List" layout.
// Plain code with no screen calls, so it can be tested on a computer
// (tests/test_power_layout.cpp).
#include <stdint.h>
#include "MiniPowerPlan.h"

namespace uspmini {

/** How the Power screen shows today's plan (setting "miniPowerLayout"). */
enum class PowerLayout : uint8_t {
  Bands = 0,  // two 12-hour bands and tomorrow's band (the original screen)
  List = 1,   // list of the next outages and a thin 24-hour band
  Grid = 2,   // 24 hour cells in 3 rows of 8, and tomorrow's band
};

/** True for a value the setting may hold (0, 1 or 2). */
inline bool validPowerLayout(int value) { return value >= 0 && value <= 2; }

// Rows of the list. When there are more outages than rows, the last row
// says "N more" instead, so the list never hides that more are coming.
constexpr unsigned kPowerEventRows = 3;

/** One outage in the list: planned (Off) or possible (Possible). */
struct PowerEvent {
  // Minutes of the day. end 1440 = midnight; above 1440 the outage goes on
  // into the next day (1560 = 02:00 tomorrow).
  uint16_t start = 0, end = 0;
  PowerSlot kind = PowerSlot::Unknown;
  bool tomorrow = false;        // true: the outage is on the next day
};

/** Outages to show: the first `shown` items, then "`more` more". */
struct PowerEventList {
  PowerEvent items[kPowerEventRows];
  uint8_t shown = 0;
  uint8_t more = 0;
  // True when the plan has no gap from now to its end, so "no more
  // outages" can be said; false when some time is not covered by the plan.
  bool complete = false;
};

/**
 * Add the outages of one day that have not ended at `minute`.
 *
 * Pieces of the same kind that touch (16:00-18:00 and 18:00-20:00) are
 * joined into one outage, as the countdown does. An outage that runs to
 * midnight and goes on at 00:00 of the next day with the same kind is one
 * outage too (22:00-02:00, 4 hours). Gaps are never joined: a gap means
 * "no information", not "power on".
 *
 * @param day       a validated day (validDay).
 * @param minute    minute of the day now; -1 keeps every outage.
 * @param tomorrow  true when `day` is the next day.
 * @param list      list to fill; only the first rows are stored.
 * @param total     number of outages found so far, counted up.
 * @param carry     kind of the previous day's last outage when it runs to
 *                  midnight, else Unknown; updated for the next day.
 */
inline void addPowerEvents(const PowerDay& day, int minute, bool tomorrow,
                           PowerEventList& list, unsigned& total, PowerSlot& carry) {
  for (unsigned i = 0; i < day.count; ++i) {
    PowerInterval v = day.slots[i];
    if (v.kind != PowerSlot::Off && v.kind != PowerSlot::Possible) continue;
    // Join the following pieces of the same kind that start where this ends.
    while (i + 1 < day.count && day.slots[i + 1].kind == v.kind &&
           day.slots[i + 1].start == v.end)
      v.end = day.slots[++i].end;
    if (int(v.end) <= minute) continue;  // already over
    const bool goesOn = tomorrow && total && v.start == 0 && v.kind == carry;
    carry = !tomorrow && v.end == 1440 ? v.kind : PowerSlot::Unknown;
    if (goesOn) {
      // The outage of the evening before goes on: lengthen it, do not count it.
      if (total <= kPowerEventRows) list.items[total - 1].end = uint16_t(1440 + v.end);
      continue;
    }
    if (total < kPowerEventRows) list.items[total] = {v.start, v.end, v.kind, tomorrow};
    ++total;
  }
}

/**
 * List of the coming outages: today's that are not over yet, then
 * tomorrow's (pass nullptr for a day that is not known).
 *
 * Up to 3 outages fill the 3 rows. With 4 or more, 2 rows show the
 * nearest ones and the third row tells how many more there are.
 * `complete` tells whether the plan covers all the time from now on.
 */
inline PowerEventList powerEvents(const PowerDay* today, const PowerDay* tomorrow,
                                  int minute) {
  PowerEventList list;
  unsigned total = 0;
  PowerSlot carry = PowerSlot::Unknown;
  if (today) addPowerEvents(*today, minute, false, list, total, carry);
  if (tomorrow) addPowerEvents(*tomorrow, -1, true, list, total, carry);
  list.shown = uint8_t(total <= kPowerEventRows ? total : kPowerEventRows - 1);
  list.more = uint8_t(total - list.shown);
  list.complete = today && coveredFrom(*today, minute < 0 ? 0u : unsigned(minute)) &&
                  (!tomorrow || coveredFrom(*tomorrow, 0));
  return list;
}

}  // namespace uspmini
