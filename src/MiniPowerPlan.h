#pragma once
#include <stdint.h>
namespace uspmini {
enum class PowerSlot : uint8_t { Unknown, NotPlanned, Off, Possible };
struct PowerInterval { uint16_t start,end; PowerSlot kind; };
struct PowerDay {
  uint32_t date=0;
  bool confirmed=false;
  uint8_t count=0;
  PowerInterval slots[8]{};
};
inline bool validDay(const PowerDay& d) {
  if(!d.date || d.count>8)return false;
  uint16_t end=0;
  for(unsigned i=0;i<d.count;++i) {
    const auto& s=d.slots[i];
    if(s.start<end || s.end<=s.start || s.end>1440 ||
       s.kind==PowerSlot::Unknown || uint8_t(s.kind)>3)return false;
    end=s.end;
  }
  return true;
}

/**
 * True when the plan of a validated day says something about every minute
 * from `from` up to (not including) `to`: no gap is left between its
 * intervals in that time.
 *
 * A gap means "the operator said nothing about this time", so the panel
 * must not promise anything about it.
 *
 * @param d     a day that passed validDay().
 * @param from  first minute to check, 0..1440.
 * @param to    minute after the last one to check, 0..1440; when `to` is
 *              not after `from` there is nothing to check (true).
 */
inline bool coveredBetween(const PowerDay& d, unsigned from, unsigned to) {
  unsigned at=from;
  for(unsigned i=0;i<d.count&&at<to;++i) {
    const auto& s=d.slots[i];
    if(s.end<=at)continue;       // over before the checked time
    if(s.start>at)return false;  // a gap before this interval
    at=s.end;
  }
  return at>=to;
}

/**
 * True when the plan of a validated day covers every minute from `from`
 * up to midnight (see coveredBetween()). 1440 is always covered.
 */
inline bool coveredFrom(const PowerDay& d, unsigned from) {
  return coveredBetween(d,from,1440);
}
}
