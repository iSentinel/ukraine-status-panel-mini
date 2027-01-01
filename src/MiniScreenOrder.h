#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>
#include "MiniRotation.h"

namespace uspmini {
// How the order of the screens is saved. There are two forms, and the panel
// writes both:
//
// 1. "miniScreenList", a text with the name of every screen, first to last:
//      time:20,world,weather,-weather2,power:60
//    "-" means the screen is off, ":20" is its own time in seconds. It has
//    room for 32 screens.
// 2. The older settings: "miniScreens" (which screens are on), the list of
//    numbers "miniScreenOrder", the seconds in "miniRotation" and the places
//    in "miniOwn". Firmware 0.7.0 and older knows only these, so a panel that
//    goes back to it keeps its screens. They also work for a program that
//    changes only one of them. They hold only the numbers 0 to 17.
//
// When both are given, the text counts.

// ---- The older list of numbers --------------------------------------------
// It holds the screens 0 to 15; the owner's screens stay where they are.
// Seven is the alert screen of the rotation. Screens that are off are in the
// list too, so they keep their places.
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
constexpr uint8_t kNumberedIds=16;

/** A screen added after the first eight, and where an older list gets it. */
struct AddedScreen {
  uint8_t id;      // screen ID
  uint8_t after;   // put right after this screen; kAtEnd: at the end
};
constexpr uint8_t kAtEnd=255;
// Oldest first. Only the screens of the older list of numbers are here.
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

/** Put `ids` into the places of the order that hold a number below `limit`. */
inline void replaceScreens(ScreenOrder& order,uint8_t limit,const uint8_t* ids) {
  for(uint8_t& id:order.ids)if(id<limit)id=*ids++;
}

/**
 * Read a saved screen order (a JSON list of screen IDs).
 *
 * @return true and the new order in `result`; false (and `result`
 *         unchanged) when the list is not a valid order.
 */
inline bool readScreenOrder(JsonVariantConst value,ScreenOrder& result) {
  const JsonArrayConst slots=value.as<JsonArrayConst>();
  if(slots.size()<kNumberedIds-kAddedCount||slots.size()>kNumberedIds)return false;
  uint16_t base=0xFFFF;   // the first eight screens: every list has them
  for(const AddedScreen& added:kAddedScreens)base&=uint16_t(~(1u<<added.id));
  uint8_t ids[kNumberedIds];
  unsigned count=0;
  uint16_t seen=0;
  for(JsonVariantConst item:slots){
    if(!item.is<uint8_t>())return false;
    const uint8_t id=item.as<uint8_t>();
    if(id>=kNumberedIds||(seen&(1u<<id)))return false;
    seen|=uint16_t(1u<<id);
    ids[count++]=id;
  }
  if((seen&base)!=base)return false;   // one of the first eight is missing
  for(const AddedScreen& added:kAddedScreens)
    if(!(seen&(1u<<added.id)))insertAfter(ids,count,added.after,added.id);
  replaceScreens(result,kNumberedIds,ids);
  return true;
}

inline void writeScreenOrder(JsonArray array,const ScreenOrder& order) {
  for(uint8_t id:order.ids)if(id<kNumberedIds)array.add(id);
}

// ---- The list with names, "miniScreenList" --------------------------------

/** What the list says: places, screens that are on and their own seconds. */
struct ScreenList {
  ScreenOrder order;
  ScreenMask on;
  uint16_t seconds[kScreenIds];   // 0: the common time
};

/** Number of the screen with this name; kScreenIds when it is unknown. */
inline uint8_t screenByName(const char* name,size_t length) {
  for(unsigned i=0;i<kScreenIds;++i) {
    const char* known=pageName(orderedPage(kDefaultScreenOrder,i));
    if(!strncmp(known,name,length)&&!known[length])return kDefaultScreenOrder.ids[i];
  }
  return kScreenIds;
}

/** Read the own seconds after ":" at `text` and move `text` behind them.
 *  @return 5..300, or 0 when it is not such a number. */
inline uint16_t readListSeconds(const char*& text) {
  unsigned value=0;
  for(unsigned digits=0;*text>='0'&&*text<='9';++text)
    if(++digits>3)return 0;
    else value=value*10+unsigned(*text-'0');
  return value<5||value>300?0:uint16_t(value);
}

/**
 * Read a list. Screens it does not name are off and go to the end, except
 * the ones that have a place beside another screen (kAddedScreens). A name
 * this firmware does not know is left out: a newer one may have written it.
 *
 * @return false when the text is wrong, names a screen twice or names no
 *         known screen; `result` is then of no use.
 */
inline bool readScreenList(const char* text,ScreenList& result) {
  result={};
  if(!text)return false;
  ScreenMask seen=0;
  unsigned count=0;
  for(;;++text) {
    const bool off=*text=='-';
    if(off)++text;
    const size_t length=strspn(text,"abcdefghijklmnopqrstuvwxyz0123456789");
    if(!length)return false;
    const uint8_t id=screenByName(text,length);
    text+=length;
    uint16_t seconds=0;
    if(*text==':'&&!(seconds=readListSeconds(++text)))return false;
    if(*text&&*text!=',')return false;
    if(id<kScreenIds) {
      if(seen&(ScreenMask(1)<<id))return false;
      seen|=ScreenMask(1)<<id;
      result.order.ids[count++]=id;
      result.seconds[id]=seconds;
      if(!off)result.on|=ScreenMask(1)<<id;
    }
    if(!*text)break;
  }
  if(!count)return false;
  result.on=savedScreens(result.on);
  for(uint8_t id:kDefaultScreenOrder.ids) {
    if(seen&(ScreenMask(1)<<id))continue;
    uint8_t after=kAtEnd;
    for(const AddedScreen& added:kAddedScreens)if(added.id==id)after=added.after;
    insertAfter(result.order.ids,count,after,id);
  }
  return true;
}

/**
 * Write a list. The alert screen and the PC screen have a place but are
 * switched on elsewhere, so they never get a "-".
 *
 * @return an empty text when there is no memory for it.
 */
inline String writeScreenList(const ScreenOrder& order,ScreenMask on,const uint16_t* seconds) {
  String text;
  if(!text.reserve(kScreenIds*16))return text;   // "-svitlobot:300," is 15 long
  for(unsigned i=0;i<kScreenIds;++i) {
    const uint8_t id=order.ids[i];
    const ScreenMask bit=ScreenMask(1)<<id;
    if(i)text+=',';
    if((kPageMask&bit)&&!(on&bit))text+='-';
    text+=pageName(orderedPage(order,i));
    if(!seconds[id])continue;
    char own[8];
    snprintf(own,sizeof(own),":%u",unsigned(seconds[id]));
    text+=own;
  }
  return text;
}
}
