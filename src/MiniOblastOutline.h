#pragma once
// Reads the outline of one region (MiniOblastShapes.h) in the size of the
// alert map screen. No drawing: tests/test_map_views.cpp.
#include <stdint.h>
#include "MiniFlashText.h"
#include "MiniOblastShapes.h"

namespace uspmini {
constexpr int kOblastWidth=111,kOblastHeight=132;   // room for the region
/** One number of a table in flash. */
inline uint16_t flashNumber(const uint16_t& place) {
  uint16_t value;
#ifdef ARDUINO
  memcpy_P(&value,&place,sizeof(value));
#else
  value=place;
#endif
  return value;
}

// The border of a region crosses one row of points at most this many times
// (tests/test_map_views.cpp counts them).
constexpr int kMaxCrossings=24;

/** Reads the outline of one region corner by corner, in screen points. */
class OutlineReader {
 public:
  OutlineReader(uint8_t area,int left,int top) {
    at_=flashNumber(kOblastStart[area-1]);
    const int width=byte(),height=byte();
    rings_=byte();
    // 256 stands for a size of one to one.
    const int wide=(kOblastWidth-1)*256/width,high=(kOblastHeight-1)*256/height;
    scale_=wide<high?wide:high;
    left_=left+(kOblastWidth-1-width*scale_/256)/2;
    top_=top+(kOblastHeight-1-height*scale_/256)/2;
  }
  /** Call `side(x0,y0,x1,y1)` for every side of every ring. */
  template<class Side> void sides(Side side) {
    for(uint8_t ring=0;ring<rings_;++ring) {
      const uint8_t corners=byte();
      int firstX,firstY,x,y;
      corner(firstX,firstY);
      x=firstX;
      y=firstY;
      for(uint8_t i=1;i<corners;++i) {
        int nextX,nextY;
        corner(nextX,nextY);
        side(x,y,nextX,nextY);
        x=nextX;
        y=nextY;
      }
      side(x,y,firstX,firstY);
    }
  }
 private:
  uint8_t byte() { return USP_TEXT_BYTE(kOblastShapes,at_++); }
  void corner(int& x,int& y) {
    x=left_+byte()*scale_/256;
    y=top_+byte()*scale_/256;
  }
  uint16_t at_=0;
  uint8_t rings_=0;
  int scale_=0,left_=0,top_=0;
};

/** Where the border crosses the row `y`, from left to right. */
inline int crossings(uint8_t area,int y,int16_t (&found)[kMaxCrossings]) {
  int count=0;
  OutlineReader(area,0,0).sides([&](int x0,int y0,int x1,int y1) {
    if((y0<=y)==(y1<=y)||count==kMaxCrossings)return;
    const int16_t x=int16_t(x0+(y-y0)*(x1-x0)/(y1-y0));
    int at=count++;
    for(;at>0&&found[at-1]>x;--at)found[at]=found[at-1];
    found[at]=x;
  });
  return count;
}
}  // namespace uspmini
