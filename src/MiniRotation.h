#pragma once
#include <stdint.h>
#include "MiniAlertState.h"
#include "MiniTouch.h"
namespace uspmini {
// The screens in rotation order. The value is the screen's bit number in the
// "miniScreens" setting (bit 2 belonged to a retired screen).
enum class Page : uint8_t { Time=0, Weather=1, Power=3, Voltage=4, Currency=5, Crypto=6, Svitlobot=8, Alert=255 };
constexpr uint16_t kTimePageMask=1;
constexpr uint16_t kWeatherPageMask=2;
constexpr uint16_t kPowerPageMask=8;
constexpr uint16_t kVoltagePageMask=16;   // mains voltage from a Shelly
constexpr uint16_t kCurrencyPageMask=32;  // exchange rates (off by default)
constexpr uint16_t kCryptoPageMask=64;    // crypto prices in USD
// The full-screen alert as one screen of the rotation. Never saved in
// "miniScreens": it is added only while an alert is on.
constexpr uint16_t kAlertPageMask=128;
constexpr uint16_t kSvitlobotPageMask=256;
constexpr uint16_t kPageMask=kTimePageMask|kWeatherPageMask|kPowerPageMask|kVoltagePageMask|
                             kCurrencyPageMask|kCryptoPageMask|kSvitlobotPageMask;
// Screens switched on in a new panel (as before the currency screen).
constexpr uint16_t kDefaultScreens=kTimePageMask|kWeatherPageMask|kPowerPageMask|kVoltagePageMask;
constexpr Page kRotationOrder[]={Page::Time,Page::Weather,Page::Power,Page::Voltage,Page::Currency,
                                 Page::Crypto,Page::Svitlobot,Page::Alert};

/**
 * Bit of one screen in the rotation mask. The alert screen has its own bit:
 * shifting by its number (255) would not work.
 */
constexpr uint16_t pageBit(Page page) {
  return page==Page::Alert?kAlertPageMask:uint16_t(1u<<uint8_t(page));
}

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
    case Page::Crypto:return "crypto";
    case Page::Svitlobot:return "svitlobot";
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

/**
 * Screens to rotate through, with the alert screen added when the owner
 * wants it in the rotation ("miniAlertInRotation") and an alert is on.
 * With the priority alert screen on, the alert takes over the whole screen
 * instead (see interruptRotation()), so nothing is added here.
 *
 * @param screens  the switched-on screens (bits of Page).
 * @param alert    the current alert state.
 * @param priority the "miniAlertPriority" setting.
 * @param inRotation the "miniAlertInRotation" setting.
 */
inline uint16_t rotationScreens(uint16_t screens,Alert alert,bool priority,bool inRotation) {
  const bool add=inRotation && !priority && alarmVisible(alert);
  return add?uint16_t(screens|kAlertPageMask):screens;
}
/** Picks the screen to show: one switched-on screen after another. */
class Rotation {
 public:
  /**
   * Return the screen to show now.
   *
   * @param now   millis().
   * @param mask  screens to rotate through (bits of Page, see pageBit()).
   * @param sec   seconds per screen (5..300).
   * @param alarm true while an alert must take over the screen.
   */
  Page update(uint32_t now,uint16_t mask,uint16_t sec,bool alarm,ScreenAction action=ScreenAction::None) {
    sec=screenInterval(sec);
    // The alert bit is not a saved screen, so visibleScreens() drops it;
    // it is put back here.
    const uint16_t screens=visibleScreens(mask);
    mask=uint16_t(screens|(mask&kAlertPageMask));
    if(alarm){interrupted_=true;return Page::Alert;}
    // A changed setting or the end of a priority alert starts again from
    // the first screen. The alert screen coming or going does not: the
    // other screens keep their turn.
    if(!started_||interrupted_||sec!=sec_||screens!=screens_){
      sec_=sec;screens_=screens;at_=now;index_=0;started_=true;interrupted_=false;
    }else if(index_>=screenCount(mask)){
      // The alert screen was shown and the alert has ended.
      at_=now;index_=0;
    }else if(action!=ScreenAction::None){
      // First means the first enabled screen, not an implicitly enabled clock.
      at_=now;
      index_=action==ScreenAction::First?0:uint8_t((index_+1)%screenCount(mask));
    }else if(uint32_t(now-at_)>=uint32_t(sec)*1000u){
      at_=now;index_=uint8_t((index_+1)%screenCount(mask));
    }
    return screenAt(mask,index_);
  }
 private:
  uint32_t at_=0;
  uint16_t sec_=0;
  uint16_t screens_=0;  // switched-on screens, without the alert screen
  uint8_t index_=0;
  bool started_=false,interrupted_=false;
};
}
