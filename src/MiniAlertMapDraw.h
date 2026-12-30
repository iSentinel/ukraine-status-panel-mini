#pragma once
// Draws the alert map (MiniAlertMap.h) on the panel's screen.
#include <stdint.h>
#include "MiniAlertMap.h"

namespace uspmini {
/** Colours of the map, ready for the screen (gfxTint()). */
struct MapInks {
  uint16_t outside;    // around Ukraine: the background of the screen
  uint16_t border;     // lines between the regions
  uint16_t home;       // the line around the panel's own region
  uint16_t level[3];   // regions without an alert, yellow and red ones
  uint16_t occupied;   // dots on the occupied territory
};

/**
 * Draw the map with its top left corner at (left, top). It takes
 * kMapWidth x kMapHeight points (MiniAlertMapShapes.h).
 *
 * A region is filled with the colour of its level. Stripes mean that the
 * level is only in some districts of the region.
 *
 * @param homeArea area with the `home` line around it (mapArea()), 0: none
 * @param occupied true puts dots on the occupied territory (MiniOccupied.h)
 */
void drawAlertMap(const AlertMap& map,const MapInks& inks,uint8_t homeArea,bool occupied,
                  int left,int top);
}  // namespace uspmini
