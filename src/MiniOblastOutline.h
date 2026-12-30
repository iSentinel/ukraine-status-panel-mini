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

/** How a region of width x height picture points is put into its room. */
struct OblastFit {
  int scale,left,top;   // a scale of 256 stands for one to one
  OblastFit(int width,int height) {
    const int wide=(kOblastWidth-1)*256/width,high=(kOblastHeight-1)*256/height;
    scale=wide<high?wide:high;
    left=(kOblastWidth-1-width*scale/256)/2;
    top=(kOblastHeight-1-height*scale/256)/2;
  }
};

/**
 * Where a place on the Earth is in the room of an enlarged region.
 *
 * @param lat,lon the place in degrees
 * @param x,y     get the place in screen points, from the corner of the room
 * @return false when the place is outside the frame around the region
 */
inline bool oblastPoint(uint8_t area,float lat,float lon,uint8_t& x,uint8_t& y) {
  const uint16_t* frame=kOblastFrames+(area-1)*4;
  const int width=flashNumber(frame[2]),height=flashNumber(frame[3]);
  const float right=(lon-kPictureWest)*kPicturePerLon-flashNumber(frame[0]);
  const float down=(kPictureNorth-lat)*kPicturePerLat-flashNumber(frame[1]);
  if(!(right>=0&&right<=width&&down>=0&&down<=height))return false;
  const OblastFit fit(width,height);
  x=uint8_t(fit.left+int(right*fit.scale/256));
  y=uint8_t(fit.top+int(down*fit.scale/256));
  return true;
}

/** Reads the outline of one region corner by corner, in screen points. */
class OutlineReader {
 public:
  OutlineReader(uint8_t area,int left,int top) {
    at_=flashNumber(kOblastStart[area-1]);
    const int width=byte(),height=byte();
    rings_=byte();
    const OblastFit fit(width,height);
    scale_=fit.scale;
    left_=left+fit.left;
    top_=top+fit.top;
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
