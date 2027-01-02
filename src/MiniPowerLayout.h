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
  Compare = 3,  // today's schedule and selected Shelly phase
  CompareHost = 4,  // today's schedule and estimated mains via SvitloBot IP
};

inline bool validPowerLayout(int value) {
  if(value>=0&&value<=2)return true;
#if defined(USP_MINI_POWER) && !USP_MINI_POWER
  return false;
#else
#if !defined(USP_MINI_SHELLY) || USP_MINI_SHELLY
  if(value==int(PowerLayout::Compare))return true;
#endif
  return value==int(PowerLayout::CompareHost);
#endif
}

// Versions 0.6.2 to 0.7 also had the layout 5, statistics of the last days.
// It may still stand in saved settings and in copies of them.
constexpr int kRetiredStatsLayout = 5;
/** True for a layout that settings may name: a valid one or the retired. */
inline bool acceptedPowerLayout(int value) {
  return value==kRetiredStatsLayout||validPowerLayout(value);
}
/**
 * What the retired layout becomes: today's plan with today's totals, by the
 * Shelly or by the device that answers a ping, or the usual look without them.
 */
inline uint8_t replacedStatsLayout(bool shelly, bool host) {
  if(shelly&&validPowerLayout(int(PowerLayout::Compare)))return uint8_t(PowerLayout::Compare);
  if(host&&validPowerLayout(int(PowerLayout::CompareHost)))return uint8_t(PowerLayout::CompareHost);
  return uint8_t(PowerLayout::Bands);
}

/** True for a look that shows the measured mains next to the plan. */
inline bool comparesPower(int value) {
  return value==int(PowerLayout::Compare)||value==int(PowerLayout::CompareHost);
}

// ---------------------------------------------------------------------------
// Where the parts of the Power screen go, in screen points (240 x 240).
// The alert footer starts at y=200, so nothing here goes below y=198.
// ---------------------------------------------------------------------------
constexpr int kPowerCardTop = 26;      // top of the countdown card
constexpr int kPowerCardTall = 72;     // card with the progress bar
constexpr int kPowerCardShort = 58;    // card without it ("large cells")
constexpr int kPowerBottomLineY = 183; // tomorrow's band or the note
constexpr int kPowerAreaEnd = 199;     // first row the plan may not use
constexpr int kPowerCellGap = 2;       // space between two rows of cells

// Store only final pixel dimensions here. Layout arithmetic stays signed.
static_assert(kPowerAreaEnd <= UINT8_MAX, "Power layout needs wider coordinates");
/** Sizes that change with the "large cells" settings. */
struct PowerGeometry {
  uint8_t cardH;    // height of the countdown card
  bool progress;    // true: the card has the progress bar
  bool note;        // true: the note "plan, not live" is shown when
                    // tomorrow's plan is not known
  uint8_t cellY;    // top of the first row of hour cells (Grid)
  uint8_t cellH;    // height of one hour cell (Grid)
  bool bottomLine;  // true: tomorrow's band or the note is drawn at y 183
};

/** What the owner chose for the Grid layout with "large cells". */
struct PowerLargeCells {
  bool on = false;        // "large cells" setting
  bool progress = false;  // keep the progress bar in the card
  bool note = false;      // keep the note "plan, not live"
};

/**
 * Sizes of the Power screen.
 *
 * Without "large cells" (or in the Bands and List layouts) the screen
 * stays as it always was: a tall card with the progress bar, cells 24
 * points high and the bottom line with tomorrow's band or the note
 * "plan, not live".
 *
 * With "large cells" in the Grid layout the progress bar and the note are
 * each shown only when chosen (without the note the title says "Plan").
 * Tomorrow's band is drawn when tomorrow's plan is known. The cells take
 * all the room that is left: from 24 points high (bar and bottom line)
 * up to 35 (neither).
 *
 * @param layout        the chosen layout.
 * @param large         the "large cells" settings.
 * @param tomorrowKnown true when tomorrow's plan can be shown.
 */
inline PowerGeometry powerGeometry(PowerLayout layout, PowerLargeCells large,
                                   bool tomorrowKnown) {
  if (layout != PowerLayout::Grid || !large.on)
    return {kPowerCardTall, true, true, 102, 24, true};
  const int cardH = large.progress ? kPowerCardTall : kPowerCardShort;
  const int cellY = kPowerCardTop + cardH + 4;
  const bool bottomLine = tomorrowKnown || large.note;
  // Lowest row the white frame of the current hour may use (the frame is
  // drawn 1 point round its cell): 3 points above the bottom line, as in
  // the usual grid, or right above the alert footer.
  const int frameEnd = bottomLine ? kPowerBottomLineY - 4 : kPowerAreaEnd - 2;
  // Three rows of cells and two gaps; the frame row comes right after them.
  const int cellH = (frameEnd - cellY - 2 * kPowerCellGap) / 3;
  return {uint8_t(cardH), large.progress, large.note, uint8_t(cellY), uint8_t(cellH), bottomLine};
}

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
