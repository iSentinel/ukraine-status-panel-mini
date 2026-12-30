#pragma once
// Draws one enlarged region and the small signs of the threats for the
// alert map screen (docs/ALERT_MAP.md).
#include <stdint.h>
#include "MiniAlertMapDraw.h"
#include "MiniOblastOutline.h"   // kOblastWidth, kOblastHeight

namespace uspmini {
constexpr int kSignSize=11;                         // one sign, with its edge

/**
 * Draw one region as large as it fits into kOblastWidth x kOblastHeight
 * points, in the middle of that room, whose top left corner is (left, top).
 *
 * The colours mean the same as on the map of Ukraine: the whole region has
 * the colour of its level, stripes mean a level only in some districts.
 * Where these districts are is not shown.
 *
 * @param area number of the region, mapArea(), 1 to kMapAreas
 * @param occupied true puts dots on the occupied territory (MiniOccupied.h)
 * @return true when the region got such dots
 */
bool drawOblast(const AlertMap& map,const MapInks& inks,uint8_t area,bool occupied,
                int left,int top);

/**
 * Draw the sign of one kind of threat, kSignSize points wide and high.
 *
 * @param kind one bit of ThreatBits (MiniThreat.h)
 */
void drawThreatSign(uint8_t kind,int left,int top);

/**
 * Draw the signs of the targets at their places in the enlarged region.
 *
 * @param left,top the same corner as for drawOblast()
 */
void drawOblastMarks(const OblastMarks& marks,int left,int top);

/**
 * Draw the signs of a region on the map of Ukraine: at most two, the most
 * dangerous kinds first. A "+" after them means that there are more kinds.
 *
 * @param kinds bits of ThreatBits; 0 draws nothing
 * @param mapLeft,mapTop top left corner of the map (drawAlertMap())
 */
void drawAreaSigns(uint8_t kinds,uint8_t area,int mapLeft,int mapTop);
}  // namespace uspmini
