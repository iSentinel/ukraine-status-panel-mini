#pragma once
#include <ArduinoJson.h>
#include "MiniRotation.h"

namespace uspmini {
// The wire IDs are mask bit numbers. Seven is the transient alert slot.
// Persist all slots so hidden and disabled screens retain their positions.
inline bool readScreenOrder(JsonVariantConst value,uint32_t& result) {
  const JsonArrayConst slots=value.as<JsonArrayConst>();
  if(slots.size()!=kOrderSize)return false;
  uint16_t seen=0;
  uint32_t packed=0;
  unsigned shift=0;
  for(JsonVariantConst item:slots){
    if(!item.is<uint8_t>())return false;
    const uint8_t id=item.as<uint8_t>();
    if(id>8||id==2||(seen&(1u<<id)))return false;
    seen|=uint16_t(1u<<id);
    packed|=uint32_t(id)<<shift;
    shift+=4;
  }
  if(seen!=(kPageMask|kAlertPageMask))return false;
  result=packed;
  return true;
}

inline void writeScreenOrder(JsonArray array,uint32_t order) {
  for(unsigned i=0;i<kOrderSize;++i)array.add(screenId(order,i));
}
}
