#pragma once
#include <ArduinoJson.h>
#include "MiniRotation.h"

namespace uspmini {
// The wire IDs are mask bit numbers. Seven is the transient alert slot.
// Persist all slots so hidden and disabled screens retain their positions.
//
// Lists saved by older firmware are accepted too. Such a list lacks the
// newest screens of kAddedScreens; they are put in, oldest first:
//   - fuel (9): at the end;
//   - second weather (10): right after the weather screen;
//   - world clocks (11): right after the clock screen;
//   - home server values (15): at the end.

/** A screen added after the first eight, and where an older list gets it. */
struct AddedScreen {
  uint8_t id;      // screen ID
  uint8_t after;   // put right after this screen; kAtEnd: at the end
};
constexpr uint8_t kAtEnd=255;
// Oldest first. A new screen gets a new row at the end of this table.
constexpr AddedScreen kAddedScreens[]={{9,kAtEnd},{10,1},{11,0},{15,kAtEnd}};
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
  // An older list may only lack the newest screens, nothing else.
  const unsigned has=kAddedCount-(kOrderSize-slots.size());   // added screens it has
  uint16_t expected=kPageMask|kAlertPageMask;
  for(unsigned i=has;i<kAddedCount;++i)expected&=uint16_t(~(1u<<kAddedScreens[i].id));
  uint8_t ids[kOrderSize];
  unsigned count=0;
  uint16_t seen=0;
  for(JsonVariantConst item:slots){
    if(!item.is<uint8_t>())return false;
    const uint8_t id=item.as<uint8_t>();
    if(id>15||!(expected&(1u<<id))||(seen&(1u<<id)))return false;
    seen|=uint16_t(1u<<id);
    ids[count++]=id;
  }
  if(seen!=expected)return false;
  for(unsigned i=has;i<kAddedCount;++i)
    insertAfter(ids,count,kAddedScreens[i].after,kAddedScreens[i].id);
  ScreenOrder packed=0;
  for(unsigned i=0;i<count;++i)packed|=ScreenOrder(ids[i])<<(4*i);
  result=packed;
  return true;
}

inline void writeScreenOrder(JsonArray array,ScreenOrder order) {
  for(unsigned i=0;i<kOrderSize;++i)array.add(screenId(order,i));
}
}
