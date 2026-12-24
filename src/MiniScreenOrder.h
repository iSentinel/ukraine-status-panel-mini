#pragma once
#include <ArduinoJson.h>
#include "MiniRotation.h"

namespace uspmini {
// The wire IDs are mask bit numbers. Seven is the transient alert slot.
// Persist all slots so hidden and disabled screens retain their positions.
//
// Lists saved by older firmware, or by a test build that had only some of
// the added screens, are accepted too. Such a list must hold the first
// eight screens and may lack any of the screens of kAddedScreens; the
// missing ones are put in, in the order of the table:
//   - fuel (9): at the end;
//   - second weather (10): right after the weather screen;
//   - world clocks (11): right after the clock screen;
//   - diagnostics (13): at the end;
//   - sports (12): at the end;
//   - home server values (15): at the end;
//   - AIDA64 (2): at the end;
//   - alert map (14): at the end.

/** A screen added after the first eight, and where an older list gets it. */
struct AddedScreen {
  uint8_t id;      // screen ID
  uint8_t after;   // put right after this screen; kAtEnd: at the end
};
constexpr uint8_t kAtEnd=255;
// Oldest first. A new screen gets a new row at the end of this table.
// Which screens a list lacks is found from the list itself, not from its
// length, so screens made at the same time in other branches may be added
// in any order.
// "inline": one copy of the table for the whole firmware.
inline constexpr AddedScreen kAddedScreens[]={{9,kAtEnd},{10,1},{11,0},{13,kAtEnd},{12,kAtEnd},{15,kAtEnd},{2,kAtEnd},{14,kAtEnd}};
constexpr unsigned kAddedCount=sizeof(kAddedScreens)/sizeof(kAddedScreens[0]);

/** Put `id` into `ids` (holding `count` entries) right after `after`. */
inline void insertAfter(uint8_t* ids,unsigned& count,uint8_t after,uint8_t id) {
  unsigned pos=0;
  while(pos<count&&ids[pos]!=after)++pos;
  pos=pos<count?pos+1:count;   // `after` missing (or kAtEnd): at the end
  for(unsigned i=count;i>pos;--i)ids[i]=ids[i-1];
  ids[pos]=id;
  ++count;
}

/**
 * Read a saved screen order (a JSON list of screen IDs).
 *
 * @return true and the packed order in `result`; false (and `result`
 *         unchanged) when the list is not a valid order.
 */
inline bool readScreenOrder(JsonVariantConst value,ScreenOrder& result) {
  const JsonArrayConst slots=value.as<JsonArrayConst>();
  if(slots.size()<kOrderSize-kAddedCount||slots.size()>kOrderSize)return false;
  const uint16_t known=kPageMask|kAlertPageMask|4u;
  uint16_t base=known;   // the first eight screens: every list has them
  for(const AddedScreen& added:kAddedScreens)base&=uint16_t(~(1u<<added.id));
  uint8_t ids[kOrderSize];
  unsigned count=0;
  uint16_t seen=0;
  for(JsonVariantConst item:slots){
    if(!item.is<uint8_t>())return false;
    const uint8_t id=item.as<uint8_t>();
    if(id>15||!(known&(1u<<id))||(seen&(1u<<id)))return false;
    seen|=uint16_t(1u<<id);
    ids[count++]=id;
  }
  if((seen&base)!=base)return false;   // one of the first eight is missing
  for(const AddedScreen& added:kAddedScreens)
    if(!(seen&(1u<<added.id)))insertAfter(ids,count,added.after,added.id);
  ScreenOrder packed=0;
  for(unsigned i=0;i<count;++i)packed|=ScreenOrder(ids[i])<<(4*i);
  result=packed;
  return true;
}

inline void writeScreenOrder(JsonArray array,ScreenOrder order) {
  for(unsigned i=0;i<kOrderSize;++i)array.add(screenId(order,i));
}
}
