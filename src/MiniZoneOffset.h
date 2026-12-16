// MiniZoneOffset.h — remembered UTC offsets of other time zones.
//
// The clock screen's second clock and the world clock screen show the time
// of other cities. The C library knows one time zone at a time, so working
// out another zone's offset means switching the zone for a moment (see
// zoneOffset() in Clock.cpp). That is slow and makes the library copy the
// rule each time, so each zone's offset is worked out once per quarter hour
// of UTC and kept here; in between the time is plain arithmetic.
//
// Why a quarter hour is enough: summer time starts and ends on a whole
// local hour, which in zones such as Adelaide (+9:30) or Kathmandu (+5:45)
// is not a whole UTC hour, but is always a whole UTC quarter hour.
//
// Everything here is plain C++ without the chip, so it is tested on a
// computer (tests/test_world_clock.cpp).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <time.h>

namespace uspmini {

/**
 * Difference between two readings of the same moment, in seconds: the
 * local time `there` minus the UTC time `utc`. The two dates differ by
 * at most one day, so only the day of the year and the year are compared.
 */
inline long tmOffset(const tm& there, const tm& utc) {
  int days = there.tm_yday - utc.tm_yday;
  if (there.tm_year != utc.tm_year) days = there.tm_year > utc.tm_year ? 1 : -1;
  return days * 86400L + (there.tm_hour - utc.tm_hour) * 3600L +
         (there.tm_min - utc.tm_min) * 60L + (there.tm_sec - utc.tm_sec);
}

/**
 * A short fingerprint of a time zone rule (32-bit FNV-1a). Two different
 * rules of the few that a panel uses practically never share one, and it
 * takes 4 bytes instead of a 49-byte copy of the rule.
 */
inline uint32_t ruleFingerprint(const char* rule) {
  uint32_t hash = 2166136261u;
  for (; *rule; ++rule) hash = (hash ^ uint8_t(*rule)) * 16777619u;
  return hash;
}

/**
 * The offsets of a few zones, each kept for one quarter hour of UTC.
 * Room for the second clock and the four world clocks. When a sixth rule
 * comes, the entry used longest ago makes room for it.
 */
class ZoneOffsets {
 public:
  static constexpr size_t kSize = 5;

  /**
   * UTC offset of `rule` at `now`, in seconds.
   *
   * @param compute  asked for the offset when it is not kept yet; it is
   *                 called as compute(rule, now, offset) and returns false
   *                 when the offset cannot be worked out.
   * @return false when `compute` failed (nothing is kept then).
   */
  template <typename Compute>
  bool get(const char* rule, time_t now, long& offset, Compute compute) {
    const uint32_t key = ruleFingerprint(rule);
    const long quarter = long(now / 900);
    Entry* slot = find(key);
    if (slot && slot->quarter == quarter) {
      slot->used = ++clock_;
      offset = slot->offset;
      return true;
    }
    if (!compute(rule, now, offset)) return false;
    if (!slot) slot = oldest();
    *slot = Entry{key, quarter, offset, ++clock_};
    return true;
  }

 private:
  struct Entry {
    uint32_t key = 0;
    long quarter = -1;   // UTC quarter hour of the kept offset; -1 = empty
    long offset = 0;
    uint32_t used = 0;   // when it was last used (a counter, not a time)
  };

  // The entry of a rule, or nullptr when it has none.
  Entry* find(uint32_t key) {
    for (Entry& e : entries_)
      if (e.quarter >= 0 && e.key == key) return &e;
    return nullptr;
  }

  // An empty entry, or the one used longest ago.
  Entry* oldest() {
    Entry* pick = &entries_[0];
    for (Entry& e : entries_) {
      if (e.quarter < 0) return &e;
      if (e.used < pick->used) pick = &e;
    }
    return pick;
  }

  Entry entries_[kSize];
  uint32_t clock_ = 0;
};

}  // namespace uspmini
