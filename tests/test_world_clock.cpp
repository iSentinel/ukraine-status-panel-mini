// Host test of the world clock screen: tile layout, the "+1 / -1" day
// mark, and the time of other zones (MiniWorldClock.h, MiniZoneOffset.h).
//
// The zone offsets are worked out here the way Clock.cpp does it on the
// panel: switch the C library to the zone's POSIX rule for a moment, read
// local and UTC time, and switch back. Summer time changes, half and
// quarter hour zones and the change of date are checked.
//
// Build and run (tools/run_host_tests.py does the same):
//   g++ -std=c++17 -I src tests/test_world_clock.cpp -o /tmp/t && /tmp/t
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "MiniWorldClock.h"
#include "MiniZoneOffset.h"
using namespace uspmini;

namespace {

// A moment given as UTC date and time.
time_t utcAt(int year, int month, int day, int hour, int minute, int second) {
  tm t{};
  t.tm_year = year - 1900;
  t.tm_mon = month - 1;
  t.tm_mday = day;
  t.tm_hour = hour;
  t.tm_min = minute;
  t.tm_sec = second;
  return timegm(&t);
}

// Offset of `rule` at `now`, worked out as Clock.cpp does it. The test's
// own zone is put back afterwards.
bool libcOffset(const char* rule, time_t now, long& offset) {
  const char* old = getenv("TZ");
  const std::string home = old ? old : "UTC0";
  setenv("TZ", rule, 1);
  tzset();
  tm there{}, utc{};
  localtime_r(&now, &there);
  gmtime_r(&now, &utc);
  setenv("TZ", home.c_str(), 1);
  tzset();
  offset = tmOffset(there, utc);
  return true;
}

long offsetOf(const char* rule, time_t now) {
  long offset = 0;
  assert(libcOffset(rule, now, offset));
  return offset;
}

constexpr const char* kKyiv = "EET-2EEST,M3.5.0/3,M10.5.0/4";
constexpr const char* kNewYork = "EST5EDT,M3.2.0,M11.1.0";
constexpr const char* kAdelaide = "ACST-9:30ACDT,M10.1.0,M4.1.0/3";
constexpr const char* kKathmandu = "<+0545>-5:45";
constexpr const char* kAuckland = "NZST-12NZDT,M9.5.0,M4.1.0/3";

// Summer time starts and ends at the right moment, also in a +9:30 zone,
// and a +5:45 zone is 5 h 45 min ahead.
void offsets() {
  // Kyiv: summer time from 29 March 2026, 01:00 UTC.
  assert(offsetOf(kKyiv, utcAt(2026, 3, 29, 0, 59, 59)) == 2 * 3600);
  assert(offsetOf(kKyiv, utcAt(2026, 3, 29, 1, 0, 0)) == 3 * 3600);
  // New York: from 8 March 2026, 07:00 UTC (02:00 local).
  assert(offsetOf(kNewYork, utcAt(2026, 3, 8, 6, 59, 59)) == -5 * 3600);
  assert(offsetOf(kNewYork, utcAt(2026, 3, 8, 7, 0, 0)) == -4 * 3600);
  // Adelaide: from 4 October 2026, 02:00 local = 3 October, 16:30 UTC.
  assert(offsetOf(kAdelaide, utcAt(2026, 10, 3, 16, 29, 59)) == 9 * 3600 + 1800);
  assert(offsetOf(kAdelaide, utcAt(2026, 10, 3, 16, 30, 0)) == 10 * 3600 + 1800);
  assert(offsetOf(kKathmandu, utcAt(2026, 12, 16, 12, 0, 0)) == 5 * 3600 + 45 * 60);
  // New Year's Eve: Auckland is already in the next year.
  const time_t eve = utcAt(2026, 12, 31, 12, 0, 0);
  assert(offsetOf(kAuckland, eve) == 13 * 3600);
  assert(offsetOf("UTC0", eve) == 0);
}

// The day mark: +1 when that city already has the next day (also across
// the new year), -1 when it still has the previous day.
void dayMarks() {
  const time_t eve = utcAt(2026, 12, 31, 12, 0, 0);
  tm home{}, there{};
  time_t at = eve + 2 * 3600;   // Kyiv in winter
  gmtime_r(&at, &home);
  at = eve + offsetOf(kAuckland, eve);
  gmtime_r(&at, &there);
  assert(dayShift(home, there) == 1);
  assert(dayShift(there, home) == -1);
  assert(dayShift(home, home) == 0);
  // 01:30 in Kyiv is still the previous evening in New York.
  const time_t night = utcAt(2026, 12, 16, 23, 30, 0);
  at = night + 2 * 3600;
  gmtime_r(&at, &home);
  at = night + offsetOf(kNewYork, night);
  gmtime_r(&at, &there);
  assert(dayShift(home, there) == -1);
}

// Each zone is worked out once per quarter hour; up to five zones are kept,
// and a sixth one replaces the zone used longest ago.
void offsetMemory() {
  ZoneOffsets kept;
  int asked = 0;
  auto counting = [&asked](const char* rule, time_t now, long& offset) {
    ++asked;
    return libcOffset(rule, now, offset);
  };
  const time_t start = utcAt(2026, 3, 29, 0, 45, 0);   // quarter before Kyiv's change
  long offset = 0;
  assert(kept.get(kKyiv, start, offset, counting) && offset == 2 * 3600 && asked == 1);
  assert(kept.get(kKyiv, start + 899, offset, counting) && offset == 2 * 3600 && asked == 1);
  // The next quarter starts with summer time: worked out again.
  assert(kept.get(kKyiv, start + 900, offset, counting) && offset == 3 * 3600 && asked == 2);
  const char* rules[] = {kNewYork, kAdelaide, kKathmandu, kAuckland};
  for (const char* rule : rules) assert(kept.get(rule, start + 900, offset, counting));
  assert(asked == 6);
  for (const char* rule : rules) assert(kept.get(rule, start + 901, offset, counting));
  assert(kept.get(kKyiv, start + 901, offset, counting) && asked == 6);
  // A sixth zone pushes out New York, the one used longest ago.
  assert(kept.get("UTC0", start + 902, offset, counting) && asked == 7);
  assert(kept.get(kKyiv, start + 903, offset, counting) && asked == 7);
  assert(kept.get(kNewYork, start + 903, offset, counting) && asked == 8);
  // A zone that cannot be worked out is not kept.
  auto failing = [](const char*, time_t, long&) { return false; };
  assert(!kept.get("XYZ-1", start + 904, offset, failing));
  assert(kept.get("XYZ-1", start + 904, offset, counting) && asked == 9);
}

// Tiles: inside the screen, above the alert footer, never on top of each
// other, and a lone tile in a row is in the middle.
void tiles() {
  for (int count = 1; count <= kWorldClocks; ++count) {
    for (int i = 0; i < count; ++i) {
      const WorldTile a = worldTile(i, count);
      assert(a.x >= 4 && a.x + kWorldTileW <= 236);
      assert(a.y >= kWorldTop && a.y + kWorldTileH <= 200);
      for (int j = 0; j < i; ++j) {
        const WorldTile b = worldTile(j, count);
        const bool apart = a.x >= b.x + kWorldTileW || b.x >= a.x + kWorldTileW ||
                           a.y >= b.y + kWorldTileH || b.y >= a.y + kWorldTileH;
        assert(apart);
      }
    }
  }
  assert(worldTile(0, 1).x == (240 - kWorldTileW) / 2);
  assert(worldTile(2, 3).x == (240 - kWorldTileW) / 2);
  assert(worldTile(0, 2).y == worldTile(1, 2).y);
  assert(worldTile(3, 4).x == kWorldRight && worldTile(3, 4).y > worldTile(1, 4).y);
}

// Clocks without a rule do not count.
void counting() {
  ZoneClock clocks[kWorldClocks]{};
  assert(worldClockCount(clocks) == 0);
  strcpy(clocks[1].posix, kKyiv);
  strcpy(clocks[3].posix, kNewYork);
  strcpy(clocks[2].label, "ЛОНДОН");   // a name without a zone is off
  assert(worldClockCount(clocks) == 2);
}

}  // namespace

int main() {
  setenv("TZ", kKyiv, 1);   // the panel's own zone; must stay as it is
  tzset();
  offsets();
  dayMarks();
  offsetMemory();
  tiles();
  counting();
  assert(strcmp(getenv("TZ"), kKyiv) == 0);
  printf("PASS: zone offsets, summer time, day marks, offset memory, tile layout\n");
}
