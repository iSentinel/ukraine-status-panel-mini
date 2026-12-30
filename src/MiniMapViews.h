#pragma once
// The two views of the alert map screen: Ukraine and one enlarged region.
// Both belong to one screen of the rotation; with both switched on they take
// turns (docs/ALERT_MAP.md). No drawing: tests/test_map_views.cpp.
#include <stdint.h>
#include "MiniAlertMap.h"
#include "MiniRotation.h"

namespace uspmini {
// Bits of the setting "miniMap.views".
constexpr uint8_t kMapViewUkraine=1,kMapViewOblast=2;
constexpr bool validMapViews(int views) { return views>=1&&views<=3; }

/** The region to enlarge: the chosen one, or, with 0, the watched one. */
constexpr uint16_t mapRegion(uint16_t chosen,uint16_t watched) {
  return chosen?chosen:watched;
}

/** Seconds until the other view comes on a map that stays on: the map's own
 *  time from the rotation settings, or `common`, the time of all screens. */
inline uint16_t mapViewSec(const ScreenPlan& plan,uint16_t common) {
  const uint16_t own=USP_MINI_SMART_ROTATION?plan.seconds[uint8_t(Page::AlertMap)]:0;
  return own?screenInterval(own):common;
}

/** Decides which view the screen shows now. */
class MapViewTurn {
 public:
  /**
   * Call for every update of the panel's screen.
   *
   * With both views on, the other one comes each time the map screen comes
   * up again, and also after `sec` seconds when the map stays on.
   *
   * @param now   millis()
   * @param shown true while the map screen is on
   * @param views the setting: kMapViewUkraine, kMapViewOblast or both
   * @param sec   seconds per screen
   * @return the view to show: kMapViewUkraine or kMapViewOblast
   */
  uint8_t update(uint32_t now,bool shown,uint8_t views,uint16_t sec) {
    if(shown&&(!shown_||uint32_t(now-at_)>=uint32_t(sec)*1000u)) {
      oblast_=!oblast_;
      at_=now;
    }
    shown_=shown;
    if(views!=(kMapViewUkraine|kMapViewOblast))
      return views==kMapViewOblast?kMapViewOblast:kMapViewUkraine;
    return oblast_?kMapViewOblast:kMapViewUkraine;
  }
 private:
  uint32_t at_=0;
  bool shown_=false,oblast_=true;   // the first turn is Ukraine
};
}  // namespace uspmini
