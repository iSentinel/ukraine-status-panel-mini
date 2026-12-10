#pragma once
#include "MiniRegionalEvidence.h"
namespace uspmini {
// Regional feed evidence is not a certified all-clear service. The displayed
// "reported" state describes a recent accepted observation, not independently
// verified danger.
// Freshness comes from each successful, complete, validated fetch, even when
// the feed's version did not change (the provider changes it only when the
// list changes). So an alert whose record stays in the feed stays "reported".
// All-clear: when the region is missing from every successful fetch for
// about a minute (at least kClearMisses fetches AND at least kClearMs since
// the first of them), the region is shown as clear. A failed, partial or
// conflicting fetch neither moves toward all-clear nor resets the count;
// only a record for the region resets it.
// Known limit: a provider that freezes and keeps serving an old list cannot
// be told apart from a quiet one.
enum class RegionalDisplay : uint8_t {
  Unknown, ReportedWarning, ReportedActive, StaleWarning, StaleActive, Clear
};
class RegionalState {
 public:
  static constexpr uint32_t kObservationMs=30000;
  static constexpr uint8_t kClearMisses=3;     // fetches without the region
  static constexpr uint32_t kClearMs=60000;    // time since the first of them
  explicit RegionalState(uint16_t region=31):region_(validRegion(region)?region:31){}
  bool select(uint16_t region) {
    if(!validRegion(region))return false;
    if(region==region_)return true;
    region_=region;
    clear();
    return true;
  }
  // Forgets every report seen so far (the region stays selected).
  void clear() {
    last_=RegionalEvidence::Unknown;
    haveVersion_=false;
    expired_=true;
    version_=0;
    misses_=0;
    clear_=false;
  }
  uint16_t region()const{return region_;}
  // Call only after complete framing, JSON validation and authenticated TLS.
  // The provider's version is treated as an opaque change token: the same
  // token with different evidence for the region is a conflict and rejected.
  bool observe(uint16_t region,const RegionalFrame& frame,uint32_t now) {
    if(region!=region_)return false;
    if(frame.evidence!=RegionalEvidence::Unknown &&
       frame.evidence!=RegionalEvidence::Warning &&
       frame.evidence!=RegionalEvidence::Active)return false;
    if(frame.matched>frame.entries ||
       (frame.evidence==RegionalEvidence::Unknown)!=(frame.matched==0))return false;
    const bool repeated=haveVersion_ && version_==frame.version;
    if(repeated && frame.evidence!=frameEvidence_) {expired_=true;return false;}
    haveVersion_=true;
    version_=frame.version;
    frameEvidence_=frame.evidence;
    if(frame.evidence==RegionalEvidence::Unknown) {
      expired_=true;
      noteMiss(now);
      return true;
    }
    // A record for the region: fresh evidence, and the all-clear count
    // starts again.
    misses_=0;
    clear_=false;
    last_=frame.evidence;
    at_=now;
    expired_=false;
    return true;
  }
  RegionalDisplay state(uint32_t now,bool online=true)const{
    // All-clear holds only while feeds keep arriving, like a Kyiv "clear".
    if(clear_)
      return online && uint32_t(now-missAt_)<kObservationMs?
          RegionalDisplay::Clear:RegionalDisplay::Unknown;
    if(last_==RegionalEvidence::Unknown)return RegionalDisplay::Unknown;
    if(!online || uint32_t(now-at_)>=kObservationMs)expired_=true;
    if(last_==RegionalEvidence::Active)
      return expired_?RegionalDisplay::StaleActive:RegionalDisplay::ReportedActive;
    return expired_?RegionalDisplay::StaleWarning:RegionalDisplay::ReportedWarning;
  }
 private:
  // A valid feed without the region arrived at `now`.
  void noteMiss(uint32_t now) {
    missAt_=now;               // the region is still missing at this time
    if(misses_==0)firstMissAt_=now;
    if(misses_<kClearMisses)++misses_;
    if(misses_>=kClearMisses && uint32_t(now-firstMissAt_)>=kClearMs) {
      clear_=true;
      last_=RegionalEvidence::Unknown;   // the old warning is over
    }
  }
  uint16_t region_;
  uint32_t version_=0,at_=0;
  RegionalEvidence last_=RegionalEvidence::Unknown;
  RegionalEvidence frameEvidence_=RegionalEvidence::Unknown;
  bool haveVersion_=false;
  mutable bool expired_=true;
  uint32_t firstMissAt_=0,missAt_=0;   // first and latest feed without the region
  uint8_t misses_=0;                   // fetches in a row without the region
  bool clear_=false;                   // all-clear reached (see the top)
};
}
