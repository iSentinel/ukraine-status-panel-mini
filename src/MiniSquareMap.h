#pragma once
// The alert map of Ukraine for the 480 x 480 glass, in any width up to
// kSquareMapWidth. The shapes are in src/MiniSquareMapShapes.h.
#include <stdint.h>
#include "FrameCanvas.h"
#include "MiniAlertMap.h"
#include "MiniAlertMapDraw.h"   // MapInks

namespace uspmini {
constexpr int kSquareMapWidth = 452;

/** What the map shows. */
struct SquareMap {
  AlertMap levels;
  const AreaKinds* kinds = nullptr;   // signs of the threats, nullptr: none
  MapInks inks{};
  uint8_t home = 0;                   // area with a white line around it, 0: none
  bool occupied = false;              // dots on the occupied territory
};

/** Height of a map `width` points wide. */
int squareMapHeight(int width);
/** Draw the map with its top left corner at (left, top). False when there
 *  was no memory for the shapes: nothing is drawn then. */
bool drawSquareMap(FrameCanvas& canvas, const SquareMap& map, int left, int top, int width);
}  // namespace uspmini
