#include "MiniOblastDraw.h"
#if USP_MINI_ALERT_MAP
#include <Arduino_GFX_Library.h>
#include "Gfx.h"
#include "MiniMapViews.h"
#include "MiniOblastOutline.h"
#include "MiniOccupied.h"

namespace uspmini {
namespace {
// The signs, row by row, the leftmost point in bit 8. Every kind has a
// shape of its own, so it can be told without its colour.
constexpr int kSignRows=kSignSize-2;
constexpr uint16_t kSignShapes[kThreatKinds][kSignRows] USP_FLASH={
  // ballistic: a thick arrow down
  {0x038,0x038,0x038,0x038,0x1FF,0x0FE,0x07C,0x038,0x010},
  // missile: narrow, with fins below
  {0x010,0x038,0x038,0x038,0x038,0x038,0x07C,0x0D6,0x010},
  // guided bomb: round, with a tail above
  {0x06C,0x07C,0x038,0x07C,0x0FE,0x0FE,0x0FE,0x07C,0x038},
  // MiG-31K: the letter M
  {0x101,0x183,0x1C7,0x1FF,0x1BB,0x193,0x183,0x183,0x183},
  // drone: a wide triangle
  {0x010,0x010,0x038,0x038,0x07C,0x0FE,0x1FF,0x010,0x038},
  // anything else: a question mark
  {0x07C,0x0C6,0x006,0x00C,0x018,0x018,0x000,0x018,0x018},
};
constexpr uint16_t kSignInks[kThreatKinds] USP_FLASH={0xE51F,0xFC0C,0xFFFF,0xFFFF,0xFFE0,0xFFFF};
}  // namespace

bool drawOblast(const AlertMap& map,const MapInks& inks,uint8_t area,bool occupied,
                int left,int top) {
  const uint8_t part=map.districts(area);
  const uint16_t whole=inks.level[map.whole(area)];
  uint16_t row[kOblastWidth];
  int16_t cross[kMaxCrossings];
  const OblastPicture picture(area);
  OccupiedReader territory;
  bool dots=false;
  gfxWindowBegin(left,top,kOblastWidth,kOblastHeight);
  for(int y=0;y<kOblastHeight;++y) {
    const int count=crossings(area,y,cross);
    bool in=false;
    if(occupied)territory.row(picture.y(y));
    for(int x=0,next=0;x<kOblastWidth;++x) {
      for(;next<count&&cross[next]<=x;++next)in=!in;
      const bool stripe=part&&((x+y)&7)<4;
      const bool dot=occupied&&in&&occupiedDot(x,y)&&territory.at(picture.x(x));
      row[x]=!in?inks.outside:dot?inks.occupied:stripe?inks.level[part]:whole;
      dots=dots||dot;
    }
    gfxWindowRow(row,kOblastWidth);
  }
  gfxWindowEnd();
  auto* g=gfxDev();
  OutlineReader(area,left,top).sides([&](int x0,int y0,int x1,int y1) {
    g->drawLine(x0,y0,x1,y1,inks.home);
  });
  return dots;
}

void drawThreatSign(uint8_t kind,int left,int top) {
  const int index=threatRank(kind);
  const uint16_t ink=gfxTint(flashNumber(kSignInks[index]));
  uint16_t row[kSignSize];
  gfxWindowBegin(left,top,kSignSize,kSignSize);
  for(int y=0;y<kSignSize;++y) {
    const uint16_t bits=y>0&&y<=kSignRows?flashNumber(kSignShapes[index][y-1]):0;
    for(int x=0;x<kSignSize;++x)
      row[x]=bits>>(kSignRows-x)&1?ink:C_BLACK;
    gfxWindowRow(row,kSignSize);
  }
  gfxWindowEnd();
}

void drawOblastMarks(const OblastMarks& marks,int left,int top) {
  for(int i=marks.count();i-->0;) {   // the most dangerous last, so on top
    const OblastMark& mark=marks.at(i);
    const int x=constrain(mark.x-kSignSize/2,0,kOblastWidth-kSignSize);
    const int y=constrain(mark.y-kSignSize/2,0,kOblastHeight-kSignSize);
    drawThreatSign(mark.kind,left+x,top+y);
  }
}

void drawAreaSigns(uint8_t kinds,uint8_t area,int mapLeft,int mapTop) {
  uint8_t shown[2];
  int count=0,total=0;
  for(int rank=0;rank<kThreatKinds;++rank) {
    const uint8_t kind=threatAt(rank);
    if(!(kinds&kind))continue;
    if(count<2)shown[count++]=kind;
    ++total;
  }
  if(!count)return;
  const int step=kSignSize-1;   // neighbours share one dark edge
  int x=mapLeft+USP_TEXT_BYTE(kSignPlaces,(area-1)*2)-(count*step+1)/2;
  const int y=mapTop+USP_TEXT_BYTE(kSignPlaces,(area-1)*2+1)-kSignSize/2;
  for(int i=0;i<count;++i,x+=step)drawThreatSign(shown[i],x,y);
  if(total==count)return;
  auto* g=gfxDev();
  g->fillRect(x,y,6,kSignSize,C_BLACK);
  g->drawFastHLine(x,y+5,5,C_WHITE);
  g->drawFastVLine(x+2,y+3,5,C_WHITE);
}
}  // namespace uspmini
#endif  // USP_MINI_ALERT_MAP
