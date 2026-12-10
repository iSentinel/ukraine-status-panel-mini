#pragma once
#include <stdint.h>
namespace uspmini {
enum class PowerSlot : uint8_t { Unknown, NotPlanned, Off, Possible };
struct PowerInterval { uint16_t start,end; PowerSlot kind; };
struct PowerDay {
  uint32_t date=0;
  bool confirmed=false;
  uint8_t count=0;
  PowerInterval slots[8]{};
};
inline bool validDay(const PowerDay& d) {
  if(!d.date || d.count>8)return false;
  uint16_t end=0;
  for(unsigned i=0;i<d.count;++i) {
    const auto& s=d.slots[i];
    if(s.start<end || s.end<=s.start || s.end>1440 ||
       s.kind==PowerSlot::Unknown || uint8_t(s.kind)>3)return false;
    end=s.end;
  }
  return true;
}
}
