#pragma once
#include <stdint.h>
#include "MiniAlertState.h"
namespace uspmini {
// The screens in rotation order. The value is the screen's bit number in the
// "miniScreens" setting (bit 2 belonged to a retired screen).
enum class Page : uint8_t { Time=0, Weather=1, Power=3, Voltage=4, Currency=5, Alert=255 };
constexpr uint16_t kTimePageMask=1;
constexpr uint16_t kWeatherPageMask=2;
constexpr uint16_t kPowerPageMask=8;
constexpr uint16_t kVoltagePageMask=16;   // mains voltage from a Shelly
constexpr uint16_t kCurrencyPageMask=32;  // exchange rates (off by default)
constexpr uint16_t kPageMask=kTimePageMask|kWeatherPageMask|kPowerPageMask|kVoltagePageMask|
                             kCurrencyPageMask;
// Screens switched on in a new panel (as before the currency screen).
constexpr uint16_t kDefaultScreens=kTimePageMask|kWeatherPageMask|kPowerPageMask|kVoltagePageMask;
constexpr Page kRotationOrder[]={Page::Time,Page::Weather,Page::Power,Page::Voltage,Page::Currency};

/** Bit of one screen in the "miniScreens" mask. */
constexpr uint16_t pageBit(Page page) { return uint16_t(1u<<uint8_t(page)); }

/**
 * Keep only known screens. With no screen left, the clock is shown, so the
 * panel never goes blank because of a setting.
 */
inline uint16_t visibleScreens(uint16_t mask) {
  mask&=kPageMask;
  return mask?mask:kTimePageMask;
}

/** Number of screens switched on in `mask` (at least one). */
inline uint8_t screenCount(uint16_t mask) {
  uint8_t count=0;
  for(Page page:kRotationOrder) if(mask&pageBit(page)) ++count;
  return count?count:1;
}

/** The `index`-th switched-on screen of `mask`, in rotation order. */
inline Page screenAt(uint16_t mask,uint8_t index) {
  for(Page page:kRotationOrder) {
    if(!(mask&pageBit(page))) continue;
    if(index==0) return page;
    --index;
  }
  return Page::Time;
}
inline uint16_t screenInterval(uint16_t sec) {
  return sec<5?5:sec>300?300:sec;
}
inline const char* pageName(Page page) {
  switch(page) {
    case Page::Weather:return "weather";
    case Page::Power:return "power";
    case Page::Voltage:return "voltage";
    case Page::Currency:return "currency";
    case Page::Alert:return "alert";
    default:return "time";
  }
}
inline bool alarmVisible(Alert alert) {
  return alert==Alert::Active || alert==Alert::StaleActive;
}
inline bool interruptRotation(Alert alert,bool priority) {
  return priority && alarmVisible(alert);
}
/** Picks the screen to show: one switched-on screen after another. */
class Rotation {
 public:
  /**
   * Return the screen to show now.
   *
   * @param now   millis().
   * @param mask  screens to rotate through (bits of Page).
   * @param sec   seconds per screen (5..300).
   * @param alarm true while an alert must take over the screen.
   */
  Page update(uint32_t now,uint16_t mask,uint16_t sec,bool alarm) {
    sec=screenInterval(sec);
    mask=visibleScreens(mask);
    if(alarm){interrupted_=true;return Page::Alert;}
    // A changed setting or the end of an alert starts again from the first screen.
    if(!started_||interrupted_||sec!=sec_||mask!=mask_){
      sec_=sec;mask_=mask;at_=now;index_=0;started_=true;interrupted_=false;
    }else if(uint32_t(now-at_)>=uint32_t(sec)*1000u){
      at_=now;index_=uint8_t((index_+1)%screenCount(mask));
    }
    return screenAt(mask,index_);
  }
 private:
  uint32_t at_=0;
  uint16_t sec_=0;
  uint16_t mask_=0;
  uint8_t index_=0;
  bool started_=false,interrupted_=false;
};
}
