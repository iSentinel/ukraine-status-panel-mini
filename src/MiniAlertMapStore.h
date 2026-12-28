#pragma once
// The levels that the alert map screen shows, and when they can be trusted
// (docs/ALERT_MAP.md). No drawing and no network: tests/test_alert_map.cpp.
#include "MiniAlertMap.h"
#include "MiniPollPolicy.h"   // heldDataTime()

namespace uspmini {
/** Keeps the last good list of all regions. */
class AlertMapStore {
 public:
  /**
   * Take the levels of a list that was read to its end without an error.
   *
   * Two lists with the same version must say the same about every region.
   * When they do not, neither can be trusted: the levels are dropped until
   * a list with another version, or the first one again, comes. The panel's
   * own region has the same rule (RegionalState::observe() in MiniRegionalState.h).
   *
   * @param version the "version" of the list
   * @return false when the list was refused
   */
  bool accept(const AlertMap& seen,uint32_t version,uint32_t now) {
    const bool same=map_==seen;
    if(haveVersion_&&version==version_&&!same) {
      drop();
      return false;
    }
    if(!known_||!same)++revision_;
    map_=seen;
    version_=version;
    at_=now;
    known_=haveVersion_=true;
    return true;
  }
  /** The server says that the list of these levels has not changed. */
  void repeat(uint32_t now) { if(known_)at_=now; }
  /** Forget everything: the screen was switched on or off. */
  void clear() { drop(); haveVersion_=false; }
  /** Call often: the age of old levels never starts again from zero. */
  void tick(uint32_t now) { at_=heldDataTime(now,at_); }
  /** The levels, or nullptr when there are none. */
  const AlertMap* levels() const { return known_?&map_:nullptr; }
  /** Time since the list of these levels came, in milliseconds. */
  uint32_t ageMs(uint32_t now) const { return now-at_; }
  /** False when the levels are missing or too old to show. */
  bool fresh(uint32_t now) const { return known_&&ageMs(now)<kMapFreshMs; }
  /** Grows each time the levels change, so the screen redraws. */
  uint32_t revision() const { return revision_; }
 private:
  void drop() {
    if(known_)++revision_;
    known_=false;
  }
  AlertMap map_;
  uint32_t version_=0,at_=0,revision_=0;
  bool known_=false,haveVersion_=false;
};

/** Keeps the kinds of the targets of the last good target list, with an age
 *  of their own: old kinds go away and the levels of the map stay. */
class MapKindsStore {
 public:
  /** Take the kinds of a list that was read to its end without an error. */
  void accept(const AreaKinds& seen,uint32_t now) {
    if(!known_||!(kinds_==seen))++revision_;
    kinds_=seen;
    at_=now;
    known_=true;
  }
  /** Forget everything: the kinds were switched on or off. */
  void clear() {
    if(known_)++revision_;
    known_=false;
  }
  /** Call often: old kinds are forgotten, so they never look new again. */
  void tick(uint32_t now) { if(known_&&now-at_>=kMapKindsFreshMs)clear(); }
  /** The kinds, or nullptr when there are none that can be shown. */
  const AreaKinds* fresh(uint32_t now) const {
    return known_&&now-at_<kMapKindsFreshMs?&kinds_:nullptr;
  }
  /** Time since the list of these kinds came, in milliseconds. */
  uint32_t ageMs(uint32_t now) const { return now-at_; }
  /** Grows each time the kinds change, so the screen redraws. */
  uint32_t revision() const { return revision_; }
 private:
  uint32_t at_=0;
  AreaKinds kinds_;
  uint8_t revision_=0;   // starts again after 255 changes: only "other" counts
  bool known_=false;
};
}  // namespace uspmini
