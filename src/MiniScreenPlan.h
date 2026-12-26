#pragma once
#include <ArduinoJson.h>
#include "MiniFlashText.h"   // USP_KEY()
#include "MiniRotation.h"
#include "MiniScreenEvents.h"

namespace uspmini {
// The JSON form of ScreenPlan, "miniRotation" of the settings:
//   {"sec":[0,0,0,30],"pin":-1,"events":3}
// sec:    own seconds of each screen by its number (0: the common time,
//         else 5..300); numbers left out at the end have the common time.
// pin:    number of the pinned screen, -1: none.
// events: 1 an outage is near, 2 the mains went off or came back (sum).

/** True for the seconds of one screen: 0 or 5..300. */
inline bool validOwnSeconds(JsonVariantConst v) {
  return v.is<int>()&&(v.as<int>()==0||(v.as<int>()>=5&&v.as<int>()<=300));
}

/**
 * Read a plan. It is taken as a whole: one wrong value and `plan` stays as
 * it was. A key that is left out keeps its value.
 *
 * @return false when something in it is wrong.
 */
inline bool readScreenPlan(JsonVariantConst v,ScreenPlan& plan) {
  if(!v.is<JsonObjectConst>())return false;
  ScreenPlan next=plan;
  const JsonVariantConst sec=v[USP_KEY("sec")],pin=v[USP_KEY("pin")],events=v[USP_KEY("events")];
  if(!sec.isUnbound()) {
    const JsonArrayConst list=sec.as<JsonArrayConst>();
    if(!sec.is<JsonArrayConst>()||list.size()>kScreenIds)return false;
    for(uint16_t& one:next.seconds)one=0;
    unsigned i=0;
    for(JsonVariantConst item:list) {
      if(!validOwnSeconds(item))return false;
      next.seconds[i++]=item.as<uint16_t>();
    }
  }
  if(!pin.isUnbound()) {
    const int id=pin.is<int>()?pin.as<int>():-2;
    // 7 is the alert screen: it is never pinned.
    if(id<-1||id>=int(kScreenIds)||id==7)return false;
    next.pinned=id<0?kNoPin:uint8_t(id);
  }
  if(!events.isUnbound()) {
    if(!events.is<int>()||events.as<int>()<0||events.as<int>()>kAllEvents)return false;
    next.events=events.as<uint8_t>();
  }
  plan=next;
  return true;
}

/** Write a plan, without the zeros at the end of the seconds. */
inline void writeScreenPlan(JsonObject o,const ScreenPlan& plan) {
  unsigned count=kScreenIds;
  while(count&&!plan.seconds[count-1])--count;
  const auto sec=o[USP_KEY("sec")].to<JsonArray>();
  for(unsigned i=0;i<count;++i)sec.add(plan.seconds[i]);
  o[USP_KEY("pin")]=plan.pinned==kNoPin?-1:int(plan.pinned);
  o[USP_KEY("events")]=plan.events;
}
} // namespace uspmini
