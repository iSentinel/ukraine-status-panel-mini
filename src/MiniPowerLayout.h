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
  uint16_t start = 0, end = 0;  // minutes of the day, end 1440 = midnight
  PowerSlot kind = PowerSlot::Unknown;
  bool tomorrow = false;        // true: the outage is on the next day
};

/** Outages to show: the first `shown` items, then "`more` more". */
struct PowerEventList {
  PowerEvent items[kPowerEventRows];
  uint8_t shown = 0;
  uint8_t more = 0;
};

/**
 * Add the outages of one day that have not ended at `minute`.
 *
 * Pieces of the same kind that touch (16:00-18:00 and 18:00-20:00) are
 * joined into one outage, as the countdown does. Gaps are never joined:
 * a gap means "no information", not "power on".
 *
 * @param day       a validated day (validDay).
 * @param minute    minute of the day now; -1 keeps every outage.
 * @param tomorrow  true when `day` is the next day.
 * @param list      list to fill; only the first rows are stored.
 * @param total     number of outages found so far, counted up.
 */
inline void addPowerEvents(const PowerDay& day, int minute, bool tomorrow,
                           PowerEventList& list, unsigned& total) {
  for (unsigned i = 0; i < day.count; ++i) {
    PowerInterval v = day.slots[i];
    if (v.kind != PowerSlot::Off && v.kind != PowerSlot::Possible) continue;
    // Join the following pieces of the same kind that start where this ends.
    while (i + 1 < day.count && day.slots[i + 1].kind == v.kind &&
           day.slots[i + 1].start == v.end)
      v.end = day.slots[++i].end;
    if (int(v.end) <= minute) continue;  // already over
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
 */
inline PowerEventList powerEvents(const PowerDay* today, const PowerDay* tomorrow,
                                  int minute) {
  PowerEventList list;
  unsigned total = 0;
  if (today) addPowerEvents(*today, minute, false, list, total);
  if (tomorrow) addPowerEvents(*tomorrow, -1, true, list, total);
  list.shown = uint8_t(total <= kPowerEventRows ? total : kPowerEventRows - 1);
  list.more = uint8_t(total - list.shown);
  return list;
}

}  // namespace uspmini
