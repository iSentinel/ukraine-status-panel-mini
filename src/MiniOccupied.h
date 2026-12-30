#pragma once
// Tells which points of the alert map are occupied territory
// (docs/ALERT_MAP.md). The territory is a fixed table in the firmware
// (MiniOccupiedArea.h). It has nothing to do with the alerts: no source of
// alerts is asked for it, and it never changes a level.
// No drawing: tests/test_occupied.cpp.
#include <stdint.h>
#include "MiniOblastOutline.h"
#include "MiniOccupiedArea.h"

namespace uspmini {
/** Reads the table of the occupied territory row by row. Places are points of
 *  the picture of the regions, kPictureWidth x kPictureHeight. */
class OccupiedReader {
 public:
  /** Go to the row of the point `y`. The rows must be asked from top to
   *  bottom: a row above the last one asked is not read again. */
  void row(int y) {
    const int wanted=y/kOccupiedCell;
    while(row_<wanted&&row_+1<kOccupiedRows) {
      count_=byte();
      for(uint8_t i=0;i<count_;++i)changes_[i]=byte();
      ++row_;
    }
  }
  /** True when the point `x` of this row is occupied. */
  bool at(int x) const {
    const int cell=x/kOccupiedCell-kOccupiedLeft;
    bool occupied=false;
    for(uint8_t i=0;i<count_&&changes_[i]<=cell;++i)occupied=!occupied;
    return occupied;
  }
 private:
  uint8_t byte();   // the next number of the table (MiniOccupied.cpp)
  uint16_t at_=0;
  int16_t row_=-1;
  uint8_t count_=0,changes_[kMaxOccupiedChanges];
};

/** The point of the picture under the middle of point `at` of a map that is
 *  `size` points wide (or high) and shows all `picture` points. */
constexpr int picturePoint(int at,int size,int picture) {
  return (2*at+1)*picture/(2*size);
}

/** Turns points of the room of an enlarged region into points of the
 *  picture. The opposite of oblastPoint(). */
class OblastPicture {
 public:
  explicit OblastPicture(uint8_t area):
    fit_(flashNumber(kOblastFrames[(area-1)*4+2]),flashNumber(kOblastFrames[(area-1)*4+3])),
    left_(flashNumber(kOblastFrames[(area-1)*4])),top_(flashNumber(kOblastFrames[(area-1)*4+1])) {}
  int x(int point) const { return place(point-fit_.left,left_); }
  int y(int point) const { return place(point-fit_.top,top_); }
 private:
  int place(int inside,int start) const {
    return start+(inside>0?inside*256/fit_.scale:0);
  }
  OblastFit fit_;
  int left_,top_;
};

/** True for the points of the occupied territory that get the dark colour:
 *  every second one. The level of the alert stays visible between them. */
constexpr bool occupiedDot(int x,int y) { return (x+y)&1; }
}  // namespace uspmini
