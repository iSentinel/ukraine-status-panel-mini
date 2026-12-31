#include "MiniSquareMap.h"
#if USP_SQUARE_SCREEN && USP_MINI_ALERT_MAP
#include <stdlib.h>
#include "MiniMapViews.h"
#include "MiniOblastOutline.h"
#include "MiniOblastShapes.h"
#include "MiniOccupied.h"
#include "MiniSquareMapShapes.h"
#include "MiniSquareParts.h"

namespace uspmini {
namespace {
static_assert(kMapWidth == kSquareMapWidth, "make the shapes again");
constexpr int kSmallMapWidth = 232;   // the signs have their places on this map

/** The area of every point of the map, unpacked once. nullptr: no memory. */
const uint8_t* mapAreas() {
  static uint8_t* areas = nullptr;
  if (areas) return areas;
  areas = static_cast<uint8_t*>(malloc(kMapWidth * kMapHeight));   // large: external memory
  uint8_t* out = areas;
  for (size_t at = 0; areas && at < sizeof(kMapRuns);) {
    const uint8_t head = USP_TEXT_BYTE(kMapRuns, at++);
    uint8_t length = head & 7;   // 0: the length is in the next byte
    if (!length) length = USP_TEXT_BYTE(kMapRuns, at++);
    while (length--) *out++ = head >> 3;
  }
  return areas;
}

/** Draws one map; the shapes are read with a step that fits its width. */
class MapPainter {
 public:
  MapPainter(FrameCanvas& canvas, const SquareMap& map, const uint8_t* areas, int width)
      : canvas_(canvas), map_(map), areas_(areas), width_(width), height_(squareMapHeight(width)) {}

  void draw(int left, int top) {
    for (int y = 0; y < height_; ++y) {
      uint16_t* out = canvas_.pixels() + (top + y) * FrameCanvas::kWidth + left;
      if (map_.occupied) territory_.row(picturePoint(y, height_, kPictureHeight));
      for (int x = 0; x < width_; ++x) {
        const uint8_t area = areaAt(x, y);
        const uint8_t near[] = {areaAt(x - 1, y), areaAt(x, y - 1), areaAt(x + 1, y), areaAt(x, y + 1)};
        if (area || near[0] || near[1]) out[x] = ink(area, near, x, y);
      }
    }
    for (uint8_t area = 1; map_.kinds && area <= kMapAreas; ++area) signs(area, left, top);
  }

 private:
  uint8_t areaAt(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return 0;
    return areas_[y * kMapWidth / width_ * kMapWidth + x * kMapWidth / width_];
  }

  uint16_t ink(uint8_t area, const uint8_t (&near)[4], int x, int y) {
    const uint8_t home = map_.home;
    for (const uint8_t beside : near)
      if (home && area != beside && (area == home || beside == home)) return map_.inks.home;
    if (area != near[0] || area != near[1]) return map_.inks.border;
    if (map_.occupied && occupiedDot(x, y) && territory_.at(picturePoint(x, width_, kPictureWidth)))
      return map_.inks.occupied;
    const uint8_t part = map_.levels.districts(area);
    const bool stripe = part && ((x + y) & 7) < 4;   // the level only in some districts
    return map_.inks.level[stripe ? part : map_.levels.whole(area)];
  }

  /** At most two signs, the most dangerous kinds of the area. */
  void signs(uint8_t area, int left, int top) {
    const uint8_t kinds = map_.kinds->of(area);
    uint8_t shown[2];
    int count = 0;
    for (int rank = 0; rank < kThreatKinds && count < 2; ++rank)
      if (kinds & threatAt(rank)) shown[count++] = threatAt(rank);
    const float size = width_ > 400 ? 24 : 20;
    const float scale = float(width_) / kSmallMapWidth;
    float x = left + USP_TEXT_BYTE(kSignPlaces, (area - 1) * 2) * scale - (count - 1) * size / 2;
    const float y = top + USP_TEXT_BYTE(kSignPlaces, (area - 1) * 2 + 1) * scale;
    for (int i = 0; i < count; ++i, x += size) squareThreat(canvas_, shown[i], x, y, size);
  }

  FrameCanvas& canvas_;
  const SquareMap& map_;
  const uint8_t* areas_;
  OccupiedReader territory_;
  int width_, height_;
};
}  // namespace

int squareMapHeight(int width) { return kMapHeight * width / kMapWidth; }

bool drawSquareMap(FrameCanvas& canvas, const SquareMap& map, int left, int top, int width) {
  const uint8_t* areas = mapAreas();
  if (!areas) return false;
  MapPainter(canvas, map, areas, width).draw(left, top);
  return true;
}
}  // namespace uspmini
#endif  // USP_SQUARE_SCREEN && USP_MINI_ALERT_MAP
