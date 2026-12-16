// MiniZoneOffset.h — remembered UTC offsets of other time zones.
//
// The clock screen's second clock and the world clock screen show the time
// of other cities. The C library knows one time zone at a time, so working
// out another zone's offset means switching the zone for a moment (see
// zoneOffset() in Clock.cpp). That is slow and makes the library copy the
// rule each time, so each zone's offset is worked out once per quarter hour
// of UTC and kept here; in between the time is plain arithmetic.
//
// Why a quarter hour is enough: the panel takes only rules whose offsets
// and change times are whole quarter hours (quarterHourRule() below), and
// whose offsets are those of real zones, UTC-12 to UTC+14 (so tmOffset()
// never sees dates more than one day apart). A
// change then always falls on a whole UTC quarter hour, also in zones such
// as Adelaide (+9:30) or Kathmandu (+5:45). Every zone in use today has
// such a rule.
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

// ---- Checking a POSIX time zone rule ------------------------------------------
// A rule looks like "EET-2EEST,M3.5.0/3,M10.5.0/4": the name and offset of
// the usual time, then (optionally) the name and offset of summer time and
// the days and times it starts and ends. Offsets are written west-positive
// ("-2" is two hours east of UTC). See the POSIX description of TZ.

/** Reads a rule from left to right; `at` is the next character. */
struct RuleReader {
  const char* at;
  bool digit() const { return *at >= '0' && *at <= '9'; }
  /** A number of 1..3 digits up to `most`, or -1 when there is none. */
  int number(int most) {
    if (!digit()) return -1;
    int value = 0;
    for (int n = 0; n < 3 && digit(); ++n) value = value * 10 + (*at++ - '0');
    return digit() || value > most ? -1 : value;
  }
};

/**
 * A time zone name: three or more letters ("EET"), or any letters, digits,
 * "+" and "-" in angle brackets ("<+0545>").
 */
inline bool ruleName(RuleReader& r) {
  int count = 0;
  if (*r.at == '<') {
    for (++r.at; *r.at && *r.at != '>'; ++r.at, ++count) {
      const char c = *r.at;
      const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                      r.digit() || c == '+' || c == '-';
      if (!ok) return false;
    }
    if (*r.at != '>') return false;
    ++r.at;
    return count >= 3;
  }
  while ((*r.at >= 'A' && *r.at <= 'Z') || (*r.at >= 'a' && *r.at <= 'z')) ++r.at, ++count;
  return count >= 3;
}

/**
 * A time or offset: [+|-]hh[:mm[:ss]], up to `hours` hours. It must be a
 * whole quarter hour: minutes 0, 15, 30 or 45 and no seconds. `minutes`
 * gets its value in minutes, with its sign.
 */
inline bool ruleQuarterTime(RuleReader& r, int hours, int& minutes) {
  const bool minus = *r.at == '-';
  if (*r.at == '+' || *r.at == '-') ++r.at;
  const int h = r.number(hours);
  if (h < 0) return false;
  int m = 0;
  if (*r.at == ':') {
    ++r.at;
    m = r.number(59);
    if (m < 0 || m % 15) return false;
    if (*r.at == ':' && (++r.at, r.number(59) != 0)) return false;
  }
  minutes = (minus ? -1 : 1) * (h * 60 + m);
  return true;
}

// Offsets of the zones in use: from UTC-12 to UTC+14. POSIX writes them
// west-positive, so the rule's value goes from -14 h to +12 h. Staying in
// this range keeps every local date within one day of the UTC date.
constexpr int kRuleOffsetMin = -14 * 60;
constexpr int kRuleOffsetMax = 12 * 60;
inline bool ruleOffsetInUse(int minutes) {
  return minutes >= kRuleOffsetMin && minutes <= kRuleOffsetMax;
}

/** A day of change: Jn (1..365), n (0..365) or Mm.w.d, then [/time]. */
inline bool ruleChange(RuleReader& r) {
  bool ok;
  if (*r.at == 'M') {
    ++r.at;
    const int month = r.number(12);
    ok = month >= 1 && *r.at++ == '.';
    const int week = ok ? r.number(5) : -1;
    ok = week >= 1 && *r.at++ == '.' && r.number(6) >= 0;
  } else {
    const bool julian = *r.at == 'J';
    if (julian) ++r.at;
    const int day = r.number(365);
    ok = day >= (julian ? 1 : 0);
  }
  if (!ok) return false;
  if (*r.at != '/') return true;
  ++r.at;
  int minutes = 0;
  return ruleQuarterTime(r, 167, minutes);
}

/**
 * Summer time part of a rule, after its name: an optional offset (one hour
 * east of the usual time when none is given) and the optional days of
 * change ",start[/time],end[/time]".
 */
inline bool ruleSummer(RuleReader& r, int usual) {
  int summer = usual - 60;
  if (*r.at && *r.at != ',' && !ruleQuarterTime(r, 24, summer)) return false;
  if (!ruleOffsetInUse(summer)) return false;
  if (!*r.at) return true;   // summer time on the library's usual days
  if (*r.at++ != ',' || !ruleChange(r) || *r.at++ != ',' || !ruleChange(r)) return false;
  return !*r.at;
}

/**
 * True when `rule` is a POSIX time zone rule whose offsets and change
 * times are all whole quarter hours and whose offsets are those of real
 * zones (UTC-12 to UTC+14). Only such rules are saved for the second
 * clock and the world clocks, so the remembered offsets (ZoneOffsets) are
 * always right. An empty rule means "clock off" and is accepted.
 */
inline bool quarterHourRule(const char* rule) {
  if (!*rule) return true;
  RuleReader r{rule};
  int usual = 0;
  if (!ruleName(r) || !ruleQuarterTime(r, 24, usual) || !ruleOffsetInUse(usual)) return false;
  if (!*r.at) return true;   // no summer time
  return ruleName(r) && ruleSummer(r, usual);
}

/**
 * The offsets of a few zones, each kept for one quarter hour of UTC.
 * Room for the second clock and the four world clocks. A zone is known by
 * the place of its rule in the settings (the pointer), so two zones can
 * never be mixed up; forget() must be called whenever the settings change.
 * When a sixth rule comes, the entry used longest ago makes room for it.
 */
class ZoneOffsets {
 public:
  static constexpr size_t kSize = 5;

  /**
   * UTC offset of `rule` at `now`, in seconds.
   *
   * @param rule     the rule as kept in the settings (its place is its name).
   * @param compute  asked for the offset when it is not kept yet; it is
   *                 called as compute(rule, now, offset) and returns false
   *                 when the offset cannot be worked out.
   * @return false when `compute` failed (nothing is kept then).
   */
  template <typename Compute>
  bool get(const char* rule, time_t now, long& offset, Compute compute) {
    const long quarter = long(now / 900);
    Entry* slot = find(rule);
    if (slot && slot->quarter == quarter) {
      slot->used = ++clock_;
      offset = slot->offset;
      return true;
    }
    if (!compute(rule, now, offset)) return false;
    if (!slot) slot = oldest();
    *slot = Entry{rule, quarter, offset, ++clock_};
    return true;
  }

  /** Drop every kept offset: the rules may have changed. */
  void forget() {
    for (Entry& e : entries_) e = Entry{};
  }

 private:
  struct Entry {
    const char* rule = nullptr;
    long quarter = -1;   // UTC quarter hour of the kept offset; -1 = empty
    long offset = 0;
    uint32_t used = 0;   // when it was last used (a counter, not a time)
  };

  // The entry of a rule, or nullptr when it has none.
  Entry* find(const char* rule) {
    for (Entry& e : entries_)
      if (e.quarter >= 0 && e.rule == rule) return &e;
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
