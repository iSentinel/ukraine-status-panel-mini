#include "MiniAlertMapDraw.h"
#if USP_MINI_ALERT_MAP
#include "Gfx.h"
#include "MiniAlertMapShapes.h"
#include "MiniOccupied.h"

namespace uspmini {
namespace {
constexpr int kPiece=58;   // points sent to the screen at once: a quarter of a row
static_assert(kMapWidth%kPiece==0,"a row must be a whole number of pieces");

/** Reads the areas of the map point by point from the shapes table. */
class MapReader {
 public:
  uint8_t next() {
    if(!left_) {
      const uint8_t head=byte();
      area_=head>>3;
      left_=head&7;
      if(!left_)left_=byte();
    }
    --left_;
    return area_;
  }
 private:
  uint8_t byte() { return USP_TEXT_BYTE(kMapRuns,at_++); }
  uint16_t at_=0;
  uint8_t area_=0,left_=0;
};

/** Colour inside `area` at the point (x, y). */
uint16_t fillInk(const AlertMap& map,const MapInks& inks,uint8_t area,int x,int y) {
  if(!area)return inks.outside;
  const uint8_t part=map.districts(area);
  const bool stripe=part&&((x+y)&3)<2;
  return inks.level[stripe?part:map.whole(area)];
}
}  // namespace

void drawAlertMap(const AlertMap& map,const MapInks& inks,uint8_t homeArea,bool occupied,
                  int left,int top) {
  uint8_t above[kMapWidth]={};   // the areas of the row above
  uint16_t piece[kPiece];
  MapReader reader;
  OccupiedReader territory;
  gfxWindowBegin(left,top,kMapWidth,kMapHeight);
  for(int y=0;y<kMapHeight;++y) {
    uint8_t before=0;            // the area on the left
    if(occupied)territory.row(picturePoint(y,kMapHeight,kPictureHeight));
    for(int x=0;x<kMapWidth;++x) {
      const uint8_t area=reader.next();
      // A point is a part of the line where the area changes.
      const bool line=area!=above[x]||area!=before;
      const bool home=homeArea&&(area==homeArea||above[x]==homeArea||before==homeArea);
      const bool dot=occupied&&area&&occupiedDot(x,y)&&
                     territory.at(picturePoint(x,kMapWidth,kPictureWidth));
      piece[x%kPiece]=line?(home?inks.home:inks.border):
                      dot?inks.occupied:fillInk(map,inks,area,x,y);
      above[x]=before=area;
      if(x%kPiece==kPiece-1)gfxWindowRow(piece,kPiece);
    }
  }
  gfxWindowEnd();
}

MapShapes mapShapes() { return {kMapRuns,sizeof(kMapRuns)}; }
}  // namespace uspmini
#endif  // USP_MINI_ALERT_MAP
