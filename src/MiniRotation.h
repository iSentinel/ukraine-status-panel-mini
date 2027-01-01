#pragma once
#include <math.h>
#include <stdint.h>
#include "MiniAlertMap.h"    // USP_MINI_ALERT_MAP
#include "MiniAlertState.h"
#include "MiniTouch.h"

// A build with -D USP_MINI_OWN_SCREENS=0 has no screens built by the owner.
#ifndef USP_MINI_OWN_SCREENS
#define USP_MINI_OWN_SCREENS 1
#endif

// Own time of each screen, a pinned screen and screens shown on an event
// (ScreenPlan, MiniScreenEvents.h). In every build unless it sets
// -D USP_MINI_SMART_ROTATION=0; such a build ignores the saved setting.
#ifndef USP_MINI_SMART_ROTATION
#define USP_MINI_SMART_ROTATION 1
#endif

namespace uspmini {
// The screens in rotation order. The value is the screen's bit number in the
// "miniScreens" setting (bit 2 belonged to a retired screen). Weather2 is
// the weather of the second place (ClockSettings::weather2Name). World
// is the screen of up to four clocks of other cities (MiniWorldClock.h).
// Sports is the next Formula 1 weekend (MiniSports.h). Diag is the
// diagnostics screen (MiniDiagScreen.h). Widgets shows the values from a
// home server (MiniWidget.h). AlertMap is the map of Ukraine with the
// alerts of all regions (MiniAlertMap.h). Own1 and Own2 are the screens the
// owner builds (MiniOwnScreen.h). Aida64 shows the readings of a PC: on only
// while they come, so its bit is never saved. Timer is the running timer
// (MiniTimer.h): never a screen of the rotation, so it has no bit and a
// number far from theirs.
//
// The setting "miniScreens" is older and holds only the numbers 0 to 15. The
// setting "miniScreenList" names the screens (MiniScreenOrder.h) and has room
// for every bit of ScreenMask. A new screen takes the next free number; add
// it to kPageMask, kDefaultScreenOrder, pageName() and namedPage().
enum class Page : uint8_t {
  Aida64=2,
  Time=0, Weather=1, Power=3, Voltage=4, Currency=5, Crypto=6, Svitlobot=8, Fuel=9,
                            Weather2=10, World=11, Sports=12, Diag=13, AlertMap=14, Widgets=15, Own1=16, Own2=17, Timer=254, Alert=255 };
// One bit for each screen, by its number.
using ScreenMask=uint32_t;
constexpr ScreenMask kTimePageMask=1;
constexpr ScreenMask kWeatherPageMask=2;
constexpr ScreenMask kPowerPageMask=8;
constexpr ScreenMask kVoltagePageMask=16;   // mains voltage from a Shelly
constexpr ScreenMask kCurrencyPageMask=32;  // exchange rates (off by default)
constexpr ScreenMask kCryptoPageMask=64;    // crypto prices in USD
// The full-screen alert as one screen of the rotation. Never saved in
// "miniScreens": it is added only while an alert is on.
constexpr ScreenMask kAlertPageMask=128;
constexpr ScreenMask kSvitlobotPageMask=256;
constexpr ScreenMask kFuelPageMask=512;     // fuel prices (MiniFuel.h, off by default)
constexpr ScreenMask kWeather2PageMask=1024;  // weather of the second place (off by default)
constexpr ScreenMask kWorldPageMask=2048;     // clocks of other cities (off by default)
constexpr ScreenMask kSportsPageMask=4096;    // next Formula 1 weekend (off by default)
constexpr ScreenMask kDiagPageMask=8192;      // the panel's own diagnostics (off by default)
constexpr ScreenMask kAlertMapPageMask=16384;  // alert map of Ukraine (off by default)
constexpr ScreenMask kWidgetsPageMask=32768;  // values from a home server (off by default)
constexpr ScreenMask kOwn1PageMask=65536;    // the owner's screens (MiniOwnScreen.h)
constexpr ScreenMask kOwn2PageMask=131072;
constexpr ScreenMask kOwnPageMask=kOwn1PageMask|kOwn2PageMask;
constexpr ScreenMask kPageMask=kTimePageMask|kWeatherPageMask|kPowerPageMask|kVoltagePageMask|
                             kCurrencyPageMask|kCryptoPageMask|kSvitlobotPageMask|kFuelPageMask|
                             kWeather2PageMask|kWorldPageMask|kSportsPageMask|kDiagPageMask|
                             kAlertMapPageMask|kWidgetsPageMask|kOwnPageMask;
// Screens switched on in a new panel (as before the currency screen).
// A temperature as the screens show it, in whole degrees. Values from
// -0.4 to 0 become 0, so the screen never says "-0".
inline int shownDegrees(float t) { return int(roundf(t)); }
// Combined weather only applies when both locations are enabled and valid.
constexpr bool combinedWeather(ScreenMask mask,uint8_t layout) {
  return layout!=0 && layout<=2 &&
      (mask&(kWeatherPageMask|kWeather2PageMask))==(kWeatherPageMask|kWeather2PageMask);
}
constexpr ScreenMask weatherRotationMask(ScreenMask mask,uint8_t layout) {
  return combinedWeather(mask,layout)?mask&~kWeather2PageMask:mask;
}
constexpr ScreenMask kDefaultScreens=kTimePageMask|kWeatherPageMask|kPowerPageMask|kVoltagePageMask;
constexpr uint8_t kScreenIds=18;   // numbers of all screens, 0 to 17
static_assert(kScreenIds<=sizeof(ScreenMask)*8, "a screen without a bit");

/**
 * Places of all screens in the rotation: their numbers, first to last. A
 * screen that is off keeps its place. Number 7 is the alert screen of the
 * rotation. How it is saved: MiniScreenOrder.h.
 */
struct ScreenOrder {
  uint8_t ids[kScreenIds];
  bool operator==(const ScreenOrder& o) const {
    for(unsigned i=0;i<kScreenIds;++i)if(ids[i]!=o.ids[i])return false;
    return true;
  }
  bool operator!=(const ScreenOrder& o) const { return !(*this==o); }
};
// Clock, world clocks, weather, second weather, power, currency, crypto,
// alert, Shelly, SvitloBot, fuel, diagnostics, sports, home server values,
// PC sensors, alert map, the owner's screens.
inline constexpr ScreenOrder kDefaultScreenOrder={{0,11,1,10,3,5,6,7,4,8,9,13,12,15,2,14,16,17}};
// The PC screen has a place like the others but is on only at run time.
#if USP_MINI_AIDA64
constexpr ScreenMask kAida64LiveMask=4;
static_assert(!(kPageMask & kAida64LiveMask), "live slot overlaps saved screen");
constexpr ScreenMask kTransientMask=kAlertPageMask|kAida64LiveMask;
#else
constexpr ScreenMask kTransientMask=kAlertPageMask;
#endif
constexpr Page orderedPage(const ScreenOrder& order,unsigned pos) {
  return order.ids[pos]==7?Page::Alert:Page(order.ids[pos]);
}

/** True for both weather screens: they share one look and have no clock. */
constexpr bool weatherPage(Page page) {
  return page==Page::Weather||page==Page::Weather2;
}

/**
 * Bit of one screen in the rotation mask. The alert screen has its own bit:
 * shifting by its number (255) would not work. The timer has none.
 */
constexpr ScreenMask pageBit(Page page) {
  return page==Page::Alert?kAlertPageMask:page==Page::Timer?0:ScreenMask(1)<<uint8_t(page);
}

/**
 * The screens to keep in the settings file: every known screen, also one
 * this build leaves out (the currency screen of a build with
 * USP_MINI_CURRENCY=0, the crypto screen of a build with
 * USP_MINI_CRYPTO=0, the Formula 1 screen of a build with
 * USP_MINI_SPORTS=0, the diagnostics screen of a build with
 * USP_MINI_DIAG_SCREEN=0, the home server screen of a build with
 * USP_MINI_WIDGETS=0, the alert map of a build without
 * USP_MINI_ALERT_MAP=1), so that an update to another build still has the
 * owner's choice. Leaving out happens only while the panel runs, in
 * visibleScreens(). With no screen left, the clock is kept.
 */
inline ScreenMask savedScreens(ScreenMask mask) {
  mask&=kPageMask;
  return mask?mask:kTimePageMask;
}

/**
 * Keep only known screens that this build shows. With no screen left, the
 * clock is shown, so the panel never goes blank because of a setting.
 */
inline ScreenMask visibleScreens(ScreenMask mask) {
  mask&=kPageMask;
#if defined(USP_MINI_POWER) && !USP_MINI_POWER
  mask&=~kSvitlobotPageMask;
#endif
#if defined(USP_MINI_CURRENCY) && !USP_MINI_CURRENCY
  mask&=~kCurrencyPageMask;
#endif
#if defined(USP_MINI_CRYPTO) && !USP_MINI_CRYPTO
  mask&=~kCryptoPageMask;
#endif
#if defined(USP_MINI_SPORTS) && !USP_MINI_SPORTS
  mask&=~kSportsPageMask;
#endif
#if defined(USP_MINI_DIAG_SCREEN) && !USP_MINI_DIAG_SCREEN
  mask&=~kDiagPageMask;
#endif
#if defined(USP_MINI_WIDGETS) && !USP_MINI_WIDGETS
  mask&=~kWidgetsPageMask;
#endif
#if !USP_MINI_ALERT_MAP
  mask&=~kAlertMapPageMask;
#endif
#if !USP_MINI_OWN_SCREENS
  mask&=~kOwnPageMask;
#endif
  return mask?mask:kTimePageMask;
}

/** Number of screens switched on in `mask` (at least one). */
inline uint8_t screenCount(ScreenMask mask) {
  uint8_t count=0;
  for(unsigned i=0;i<kScreenIds;++i)
    if(mask&pageBit(orderedPage(kDefaultScreenOrder,i)))++count;
  return count?count:1;
}

/** Enabled screen at an index in the selected order. */
inline Page screenAt(ScreenMask mask,uint8_t index,const ScreenOrder& order=kDefaultScreenOrder) {
  for(unsigned i=0;i<kScreenIds;++i){
    const auto page=orderedPage(order,i);
    if(!(mask&pageBit(page)))continue;
    if(!index)return page;
    --index;
  }
  return Page::Time;
}
inline uint16_t screenInterval(uint16_t sec) {
  return sec<5?5:sec>300?300:sec;
}
/** The name of a screen, also of one this build leaves out: the settings
 *  keep it for an update to another build. */
inline const char* pageName(Page page) {
  switch(page) {
    case Page::Weather:return "weather";
    case Page::Power:return "power";
    case Page::Voltage:return "voltage";
    case Page::Currency:return "currency";
    case Page::Crypto:return "crypto";
    case Page::Svitlobot:return "svitlobot";
    case Page::Fuel:return "fuel";
    case Page::Weather2:return "weather2";
    case Page::World:return "world";
    case Page::Sports:return "sports";
    case Page::Diag:return "diag";
    case Page::Widgets:return "widgets";
    case Page::AlertMap:return "map";
    case Page::Aida64:return "aida64";
    case Page::Own1:return "own1";
    case Page::Own2:return "own2";
    case Page::Timer:return "timer";
    case Page::Alert:return "alert";
    default:return "time";
  }
}
/**
 * The rotation screens of this build that have a name to ask for, one by
 * one: `index` 0, 1, 2 and so on. The alert screen is not a screen to ask
 * for.
 *
 * @return false past the last one.
 */
inline bool namedPage(uint8_t index,Page& out) {
  static constexpr Page kPages[]={Page::Time,Page::Weather,
#if !defined(USP_MINI_POWER) || USP_MINI_POWER
                                  Page::Power,
#if !defined(USP_MINI_SHELLY) || USP_MINI_SHELLY
                                  Page::Voltage,
#endif
#endif
#if !defined(USP_MINI_CURRENCY) || USP_MINI_CURRENCY
                                  Page::Currency,
#endif
#if !defined(USP_MINI_CRYPTO) || USP_MINI_CRYPTO
                                  Page::Crypto,
#endif
#if !defined(USP_MINI_POWER) || USP_MINI_POWER
                                  Page::Svitlobot,
#endif
#if !defined(USP_MINI_FUEL) || USP_MINI_FUEL
                                  Page::Fuel,
#endif
                                  Page::Weather2,
#if !defined(USP_MINI_WORLD_CLOCK) || USP_MINI_WORLD_CLOCK
                                  Page::World,
#endif
#if !defined(USP_MINI_SPORTS) || USP_MINI_SPORTS
                                  Page::Sports,
#endif
#if !defined(USP_MINI_DIAG_SCREEN) || USP_MINI_DIAG_SCREEN
                                  Page::Diag,
#endif
#if !defined(USP_MINI_WIDGETS) || USP_MINI_WIDGETS
                                  Page::Widgets,
#endif
#if USP_MINI_ALERT_MAP
                                  Page::AlertMap,
#endif
#if USP_MINI_AIDA64
                                  Page::Aida64,
#endif
#if USP_MINI_OWN_SCREENS
                                  Page::Own1,Page::Own2,
#endif
                                  };
  if(index>=sizeof(kPages)/sizeof(kPages[0]))return false;
  out=kPages[index];
  return true;
}
/**
 * Find a rotation screen by the name pageName() gives it ("time",
 * "weather", ...). The alert screen is not a screen to ask for.
 *
 * @return true and the page in `out` when the name is known.
 */
inline bool pageByName(const char* name,Page& out) {
  Page page;
  for(uint8_t i=0;namedPage(i,page);++i) {
    const char* a=name;const char* b=pageName(page);
    while(*a&&*a==*b){++a;++b;}
    if(!*a&&!*b){out=page;return true;}
  }
  return false;
}
inline bool alarmVisible(Alert alert) {
  return alert==Alert::Active || alert==Alert::StaleActive;
}
inline bool interruptRotation(Alert alert,bool priority) {
  return priority && alarmVisible(alert);
}

#if USP_MINI_AIDA64
/**
 * The "priority PC screen" of the AIDA64 settings: while PC readings are
 * fresh the PC screen stays instead of the screen the rotation chose. The
 * alert screen keeps its place, both as the priority alert screen and as
 * its turn in the rotation, so an alert is never hidden by the PC screen.
 *
 * @param chosen   the screen the rotation chose (Rotation::update()).
 * @param priority the "aida64.priority" setting.
 * @param fresh    true while PC readings are fresh.
 */
inline Page pcScreenFirst(Page chosen,bool priority,bool fresh) {
  return priority && fresh && chosen!=Page::Alert ? Page::Aida64 : chosen;
}
#endif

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
inline ScreenMask rotationScreens(ScreenMask screens,Alert alert,bool priority,bool inRotation) {
  const bool add=inRotation && !priority && alarmVisible(alert);
  return add?screens|kAlertPageMask:screens;
}
/** True for the screens the owner builds (MiniOwnScreen.h). */
constexpr bool ownPage(Page page) { return page==Page::Own1||page==Page::Own2; }

/** ScreenPlan::pinned: no screen is pinned. */
constexpr uint8_t kNoPin=255;

/**
 * The owner's wishes for the rotation, saved in the settings as
 * "miniRotation" (MiniScreenPlan.h). The numbers of the screens are the
 * ones of the screen order; 7 is the alert screen of the rotation.
 */
struct ScreenPlan {
  uint16_t seconds[kScreenIds]={};  // own time of each screen, 0: the common one
  uint8_t pinned=kNoPin;            // the screen that stays, or kNoPin
  uint8_t events=0;                 // kEventOutage | kEventMains (MiniScreenEvents.h)
};

/** Seconds one turn of `page` lasts: the owner's time for this screen, or
 *  the common time `sec`. @param plan nullptr: no own times. */
inline uint16_t screenTurn(const ScreenPlan* plan, Page page, uint16_t sec) {
  const uint16_t own=plan?plan->seconds[page==Page::Alert?7:uint8_t(page)]:0;
  return screenInterval(own?own:sec);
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
   * @param widgetsSec seconds for the home server screen, sent with its
   *        values ("sec", MiniWidget.h); 0 = `sec` as for the others.
   * @param plan own time of each screen and the pinned screen; nullptr: none.
   *        A pinned screen stays. Another one that was asked for (a touch,
   *        the web page, an event) has its turn, then the pinned one is
   *        back. While the alert screen takes its turn in the rotation,
   *        nothing is pinned, so the alert is never hidden.
   */
  Page update(uint32_t now,ScreenMask mask,uint16_t sec,bool alarm,
              ScreenAction action=ScreenAction::None,
              const ScreenOrder& order=kDefaultScreenOrder,
              uint16_t widgetsSec=0,const ScreenPlan* plan=nullptr) {
    sec=screenInterval(sec);
    const ScreenMask screens=visibleScreens(mask);
    mask=screens|(mask&kTransientMask);
    if(alarm){interrupted_=true;return Page::Alert;}
    // Track the physical slot rather than the rank among active pages.
    // A transient alert before this slot must not move the current screen.
    const uint8_t pinned=plan?plan->pinned:kNoPin;
    if(!started_||interrupted_||sec!=sec_||screens!=screens_||order!=order_||pinned!=pinned_){
      sec_=sec;screens_=screens;order_=order;pinned_=pinned;started_=true;interrupted_=false;
      if(!selectPinned(now,mask))select(now,mask,0);
    }else if(action==ScreenAction::First){
      if(!selectPinned(now,mask))select(now,mask,0);
    }else if(action==ScreenAction::Next){
      select(now,mask,slot_+1);
    }else if(!enabled(mask,slotPage(slot_))||
             uint32_t(now-at_)>=uint32_t(turnSec(sec,widgetsSec,plan))*1000u){
      if(!selectPinned(now,mask))select(now,mask,slot_+1);
    }
    return slotPage(slot_);
  }

  /**
   * Show `page` now and give it a full turn (asked from the web page).
   * Call it after update(). Nothing changes when the page is not one of
   * the screens in `mask`.
   *
   * @return true when the page is shown.
   */
  bool show(uint32_t now,ScreenMask mask,Page page) {
    if(!started_||interrupted_||!enabled(mask,page))return false;
    for(unsigned i=0;i<kScreenIds;++i){
      if(slotPage(i)!=page)continue;
      slot_=uint8_t(i);at_=now;
      return true;
    }
    return false;
  }
 private:
  // The screen at place `pos` of the order.
  Page slotPage(unsigned pos) const { return orderedPage(order_,pos); }
  // True when `page` is in the rotation now.
  static bool enabled(ScreenMask mask,Page page) { return (mask&pageBit(page))!=0; }
  // Seconds the screen shown now stays: the time that came with the values
  // of the home server screen, the owner's time for this screen, or `sec`.
  uint16_t turnSec(uint16_t sec,uint16_t widgetsSec,const ScreenPlan* plan) const {
    const Page page=slotPage(slot_);
    if(widgetsSec&&page==Page::Widgets)return screenInterval(widgetsSec);
    return screenTurn(plan,page,sec);
  }
  // Go to the pinned screen and start its turn again. False when there is
  // none, it cannot be shown now, or the alert screen is in the rotation.
  bool selectPinned(uint32_t now,ScreenMask mask) {
    if(pinned_>=kScreenIds||(mask&kAlertPageMask))return false;
    return show(now,mask,Page(pinned_));
  }
  void select(uint32_t now,ScreenMask mask,unsigned first){
    at_=now;
    for(unsigned i=0;i<kScreenIds;++i){
      slot_=uint8_t((first+i)%kScreenIds);
      if(enabled(mask,slotPage(slot_)))return;
    }
  }
  uint32_t at_=0;
  ScreenOrder order_=kDefaultScreenOrder;
  uint16_t sec_=0;
  ScreenMask screens_=0;
  uint8_t slot_=0;
  uint8_t pinned_=kNoPin;
  bool started_=false,interrupted_=false;
};
}
