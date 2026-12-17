#pragma once
#include <ArduinoJson.h>
#include "MiniRotation.h"

namespace uspmini {
// The wire IDs are mask bit numbers. Seven is the transient alert slot.
// Persist all slots so hidden and disabled screens retain their positions.
//
// Lists saved by older firmware are accepted too:
//   - 8 entries (before the fuel screen): the fuel screen goes to the end
//     and the screens below are added as for 9 entries;
//   - 9 entries (before the second weather screen): the second weather
//     screen goes right after the weather screen, then as for 10 entries;
//   - 10 entries (before the world clock screen): the world clock screen
//     goes right after the clock screen, then as for 11 entries;
//   - 11 entries (before the sports screen): the sports screen goes to
//     the end.

/** Put `id` into `ids` (holding `count` entries) right after `after`. */
inline void insertAfter(uint8_t* ids,unsigned& count,uint8_t after,uint8_t id) {
  unsigned pos=0;
  while(pos<count&&ids[pos]!=after)++pos;
  pos=pos<count?pos+1:count;   // `after` missing: put it at the end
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
  if(slots.size()<kOrderSize-4u||slots.size()>kOrderSize)return false;
  // An older list may only lack the newest screens, nothing else.
  const uint8_t newest=uint8_t(kNewestScreenId-(kOrderSize-slots.size()));
  uint8_t ids[kOrderSize];
  unsigned count=0;
  uint16_t seen=0;
  for(JsonVariantConst item:slots){
    if(!item.is<uint8_t>())return false;
    const uint8_t id=item.as<uint8_t>();
    if(id>newest||id==2||(seen&(1u<<id)))return false;
    seen|=uint16_t(1u<<id);
    ids[count++]=id;
  }
  if(newest<9)ids[count++]=9;                       // fuel: at the end
  if(newest<10)insertAfter(ids,count,1,10);         // second weather: after weather
  if(newest<11)insertAfter(ids,count,0,11);         // world clocks: after the clock
  if(newest<12)ids[count++]=12;                     // sports: at the end
  for(uint8_t id=newest+1;id<=kNewestScreenId;++id)seen|=uint16_t(1u<<id);
  if(seen!=(kPageMask|kAlertPageMask))return false;
  ScreenOrder packed=0;
  for(unsigned i=0;i<count;++i)packed|=ScreenOrder(ids[i])<<(4*i);
  result=packed;
  return true;
}

inline void writeScreenOrder(JsonArray array,ScreenOrder order) {
  for(unsigned i=0;i<kOrderSize;++i)array.add(screenId(order,i));
}
}
