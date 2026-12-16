// MiniWorldClock.h — the world clock screen: the time of up to four cities.
//
// The owner picks up to four cities on the web page (Screens -> World
// clock). Each one is a time zone and a short name for the screen. The
// screen shows them as tiles in two rows:
//
//     КИЇВ           ВАРШАВА
//     19:42          18:42
//
//     ЛОНДОН         НЬЮ-ЙОРК
//     17:42          12:42 -1
//
// "+1" or "-1" after a time means that the city already has the next day
// (or still has the previous one) compared with the panel's own date; zones
// as far apart as UTC+14 and UTC-12 can show "+2" or "-2".
//
// The panel has one clock, set by NTP. The time of each city is worked
// out from it with the city's POSIX time zone rule (MiniZoneOffset.h):
// no extra time requests and no weather requests.
//
// Everything here is plain C++ without the chip, so it is tested on a
// computer (tests/test_world_clock.cpp).
#pragma once
#include <stdint.h>
#include <time.h>

// A build with -D USP_MINI_WORLD_CLOCK=0 has no world clock screen and no
// "worldClocks" setting (an imported list is ignored); the web page hides
// it. Used where the flash slot has no room left for it.
#ifndef USP_MINI_WORLD_CLOCK
#define USP_MINI_WORLD_CLOCK 1
#endif

namespace uspmini {

/**
 * One clock of another city. The sizes are the same as those of the
 * second clock on the clock screen (ClockSettings::clock2Tz and so on).
 * An empty `posix` means that this clock is not used.
 */
struct ZoneClock {
  char tz[41];      // IANA name, e.g. "Europe/Warsaw" (only for the web page)
  char posix[49];   // POSIX TZ rule used to compute the time, e.g. "CET-1CEST,..."
  char label[37];   // city name shown on the screen, UTF-8, e.g. "ВАРШАВА"
};

constexpr int kWorldClocks = 4;   // clocks on the world clock screen

/** Number of clocks in use (those with a time zone rule). */
inline int worldClockCount(const ZoneClock (&clocks)[kWorldClocks]) {
  int count = 0;
  for (const ZoneClock& c : clocks)
    if (c.posix[0]) ++count;
  return count;
}

/** Number of the day of `t` counted from a fixed day (for differences). */
inline long dayNumber(const tm& t) {
  const long y = t.tm_year + 1900L - 1;   // whole years before this one
  return y * 365 + y / 4 - y / 100 + y / 400 + t.tm_yday;
}

/**
 * How many days another city's date is ahead of ours: 1 (it already has
 * the next day), -1 (it still has the previous day), 0 (the same day).
 * Zones as far apart as UTC+14 and UTC-12 can be two days apart: 2 or -2.
 */
inline int dayShift(const tm& home, const tm& there) {
  return int(dayNumber(there) - dayNumber(home));
}

// ---- Screen layout (240 x 240) ----------------------------------------------
// The tiles sit between the small clock at the top (y 32..48) and the
// alert footer (from y 200). Two columns of 112 points with a gap of 4.
constexpr int kWorldTileW = 112;
constexpr int kWorldTileH = 66;
constexpr int kWorldGap = 6;           // between the two rows
constexpr int kWorldTop = 56;          // top of the first row
constexpr int kWorldLeft = 6;          // left column
constexpr int kWorldRight = 122;       // right column
constexpr int kWorldLabelTop = 6;      // city name, from the tile top
constexpr int kWorldTimeTop = 30;      // time, from the tile top
constexpr int kWorldTimeH = 30;        // height of the part cleared for a new time
static_assert(kWorldTop + 2 * kWorldTileH + kWorldGap <= 200,
              "The tiles must stay above the alert footer");
static_assert(kWorldRight + kWorldTileW <= 240 - kWorldLeft, "Same margin on both sides");

/** Where one tile goes on the screen. */
struct WorldTile {
  int x, y;
};

/**
 * Place of tile `index` (0..count-1) when `count` clocks are shown. Up to
 * two clocks stand in one row in the middle of the space; three or four
 * fill two rows. A row with one tile has it in the middle.
 */
inline WorldTile worldTile(int index, int count) {
  const int rows = count > 2 ? 2 : 1;
  const int row = rows == 2 ? index / 2 : 0;
  const int top = rows == 2 ? kWorldTop : kWorldTop + (kWorldTileH + kWorldGap) / 2;
  const int inRow = rows == 2 && row == 1 ? count - 2 : (count < 2 ? count : 2);
  const int x = inRow == 1 ? (240 - kWorldTileW) / 2 : (index % 2 ? kWorldRight : kWorldLeft);
  return {x, top + row * (kWorldTileH + kWorldGap)};
}

}  // namespace uspmini
