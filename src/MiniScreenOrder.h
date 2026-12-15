#pragma once
#include <ArduinoJson.h>
#include "MiniRotation.h"

namespace uspmini {
// The wire IDs are mask bit numbers. Seven is the transient alert slot.
// Persist all slots so hidden and disabled screens retain their positions.
// A list saved before the fuel screen existed has eight entries: it is
// accepted, and the fuel screen goes to the end.
inline bool readScreenOrder(JsonVariantConst value,ScreenOrder& result) {
  const JsonArrayConst slots=value.as<JsonArrayConst>();
  const bool older=slots.size()==kOrderSize-1u;
  if(slots.size()!=kOrderSize&&!older)return false;
  uint16_t seen=0;
  ScreenOrder packed=0;
  unsigned shift=0;
  for(JsonVariantConst item:slots){
    if(!item.is<uint8_t>())return false;
    const uint8_t id=item.as<uint8_t>();
    if(id>kNewestScreenId||id==2||(seen&(1u<<id)))return false;
    seen|=uint16_t(1u<<id);
    packed|=ScreenOrder(id)<<shift;
    shift+=4;
  }
  if(older&&!(seen&(1u<<kNewestScreenId))){
    seen|=uint16_t(1u<<kNewestScreenId);
    packed|=ScreenOrder(kNewestScreenId)<<shift;
  }
  if(seen!=(kPageMask|kAlertPageMask))return false;
  result=packed;
  return true;
}

inline void writeScreenOrder(JsonArray array,ScreenOrder order) {
  for(unsigned i=0;i<kOrderSize;++i)array.add(screenId(order,i));
}
}
