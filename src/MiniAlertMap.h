#pragma once
// The alert map screen: Ukraine with every region in the colour of its alert.
//
// The levels come from the regional alert list of NEPTUN (the same list
// that a panel outside Kyiv checks for its own region, see
// MiniRegionalEvidence.h). docs/ALERT_MAP.md describes the screen.
//
// The map is only a picture for information. It never changes the panel's
// own alert, and nothing here is used to decide it. A region without a
// record in the list keeps the colour of the land: the list does not
// promise that such a region is safe.
//
// This file holds the levels of the regions and the rules (no drawing and
// no network), so they can be tried on a computer: tests/test_alert_map.cpp.
// The shapes are in MiniAlertMapShapes.h, the drawing in MiniAlertMapDraw.cpp.
#include <stdint.h>
#include <string.h>
#include "MiniAlertSource.h"   // AlertServer
#include "MiniThreat.h"

// 1 builds the screen in. Only the Ultra builds set it (platformio.ini):
// the other boards get the map after it has proved itself there.
#ifndef USP_MINI_ALERT_MAP
#define USP_MINI_ALERT_MAP 0
#endif

namespace uspmini {
/** Areas of the map: 24 regions, Crimea with Sevastopol, and, as the last
 *  one, the city of Kyiv. */
constexpr uint8_t kMapAreas=26;

/**
 * Number of the area of a region, 1 to kMapAreas, as in the shapes table.
 *
 * @param region region id of MiniRegionalEvidence.h (3, 4, 5, 8 to 28,
 *               31 for Kyiv, 9999 for Crimea and Sevastopol)
 * @return 0 for any other number
 */
constexpr uint8_t mapArea(uint16_t region) {
  return region>=3&&region<=5?uint8_t(region-2):
         region>=8&&region<=28?uint8_t(region-4):
         region==9999?25:region==31?26:0;
}

/** Alert levels of all areas, as one list of NEPTUN gave them. */
class AlertMap {
 public:
  /**
   * Note one record of the list. The highest level counts.
   *
   * @param region   region id of the record
   * @param level    1 yellow, 2 red (the numbers of RegionalEvidence)
   * @param district true for a record of one district, false for one of
   *                 the whole region
   */
  void note(uint16_t region,uint8_t level,bool district) {
    uint8_t& area=areas_[mapArea(region)];   // an unknown region goes to 0: never shown
    const uint8_t old=district?area>>4:area&15;
    if(level<=old)return;
    area=district?uint8_t(level<<4|(area&15)):uint8_t((area&0xF0)|level);
  }
  /** Level of the whole area: 0 none, 1 yellow, 2 red. */
  uint8_t whole(uint8_t area) const { return areas_[area]&15; }
  /** Highest level of the districts of the area, when it is higher than
   *  that of the whole area; otherwise 0. */
  uint8_t districts(uint8_t area) const {
    const uint8_t level=areas_[area]>>4;
    return level>whole(area)?level:0;
  }
  /** How many areas have an alert, in all of the area or in a part of it. */
  uint8_t alerts() const {
    uint8_t count=0;
    for(uint8_t area=1;area<=kMapAreas;++area)count+=areas_[area]!=0;
    return count;
  }
  bool operator==(const AlertMap& other) const {
    return !memcmp(areas_+1,other.areas_+1,kMapAreas);
  }
 private:
  // Low four bits: the level of the whole area; high four: of its districts.
  uint8_t areas_[kMapAreas+1]={};
};

/** One target in the enlarged region: its kind (one bit of ThreatBits) and
 *  its place in the room of the region, in screen points. */
struct OblastMark { uint8_t kind,x,y; };
// Signs that the enlarged region has room for.
constexpr int kOblastMarks=12;
// Two targets of one kind closer than this (in points) share one sign.
constexpr int kMarkApart=6;

/** The targets of the enlarged region, the most dangerous first. */
class OblastMarks {
 public:
  /** Add a target. When there is no room left, the least dangerous goes. */
  void add(uint8_t kind,uint8_t x,uint8_t y) {
    for(int i=0;i<count_;++i)
      if(marks_[i].kind==kind&&near(marks_[i].x,x)&&near(marks_[i].y,y))return;
    int at=count_;
    while(at>0&&threatRank(marks_[at-1].kind)>threatRank(kind))--at;
    if(at==kOblastMarks)return;
    if(count_<kOblastMarks)++count_;
    for(int i=count_-1;i>at;--i)marks_[i]=marks_[i-1];
    marks_[at]={kind,x,y};
  }
  int count() const { return count_; }
  const OblastMark& at(int index) const { return marks_[index]; }
  bool operator==(const OblastMarks& other) const {
    return count_==other.count_&&!memcmp(marks_,other.marks_,sizeof(marks_));
  }
 private:
  static bool near(int a,int b) { return a-b<kMarkApart&&b-a<kMarkApart; }
  OblastMark marks_[kOblastMarks]={};
  uint8_t count_=0;
};

/**
 * Kinds of the targets in every area, as one target list of NEPTUN gave
 * them (ThreatBits of MiniThreat.h). A kind belongs to the area as a whole;
 * only for the area shown enlarged the places of the targets are kept too.
 * An area without a kind only means that the list named no target there, not
 * that the area is safe.
 */
class AreaKinds {
 public:
  OblastMarks marks;   // the targets of the area `enlarged` with a known place
  /** @param enlarged the area whose targets get marks; 0: none */
  explicit AreaKinds(uint8_t enlarged=0):enlarged_(enlarged){}
  uint8_t enlarged() const { return enlarged_; }
  /** Note one target. A target of an unknown region is left out. */
  void note(uint16_t region,uint8_t kinds) {
    if(const uint8_t area=mapArea(region))areas_[area-1]|=kinds;
  }
  /** Kinds in the area (1 to kMapAreas); 0: none in the list. */
  uint8_t of(uint8_t area) const { return areas_[area-1]; }
  bool operator==(const AreaKinds& other) const {
    return !memcmp(areas_,other.areas_,kMapAreas)&&enlarged_==other.enlarged_&&
           marks==other.marks;
  }
 private:
  uint8_t areas_[kMapAreas]={};
  uint8_t enlarged_;
};

// Kinds older than this are no longer shown: targets move on. The levels of
// the areas have a limit of their own and stay.
constexpr uint32_t kMapKindsFreshMs=300000;
/** Wait after a request for the kinds: two minutes, so that the other
 *  sources keep their pace, or ten when the server asked to slow down. */
constexpr uint32_t mapKindsDelay(bool refused) { return refused?600000UL:120000UL; }

// A map older than this is shown in grey: the levels change within minutes.
constexpr uint32_t kMapFreshMs=180000;
/** Wait before the map's own request, after an answer with the HTTP code
 *  `status`: a minute, or ten when the server asks to slow down. */
constexpr uint32_t mapDelay(int status) {
  return status==403||status==429?600000UL:60000UL;
}
/**
 * True when the map needs a request of its own. While the alert checks go to
 * NEPTUN they already read the list of the whole country, and the map takes
 * the levels from that answer.
 */
constexpr bool mapAsksItself(AlertServer server,bool alertsOn) {
  return !alertsOn||server!=AlertServer::Neptun;
}
}  // namespace uspmini
