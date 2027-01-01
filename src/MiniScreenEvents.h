#pragma once
#include <stdint.h>
#include <initializer_list>
#include "MiniRotation.h"
#include "MiniSvitlobot.h"   // Mains

namespace uspmini {
// Screens shown because something happened: an outage of the schedule is
// near, or the mains went off or came back. The owner chooses the events
// (ScreenPlan::events); all of them are off at first.
//
// An event only asks for one of the screens that are switched on, for one
// turn, as the "show now" button of the web page does. It never changes
// what the panel knows about alerts, and it waits while an alert is on.

constexpr uint8_t kEventOutage=1;   // 30 and 10 minutes before an outage
constexpr uint8_t kEventMains=2;    // the mains went off or came back
constexpr uint8_t kAllEvents=kEventOutage|kEventMains;

constexpr uint32_t kEventRestMs=60000;     // shortest pause between two events
constexpr uint32_t kEventWaitMs=300000;    // an event older than this is dropped

/** The screen for the mains event: the first one of these that is on. */
inline bool mainsPage(ScreenMask screens,Page& out) {
  for(Page page:{Page::Svitlobot,Page::Voltage,Page::Power}) {
    if(!(screens&pageBit(page)))continue;
    out=page;
    return true;
  }
  return false;
}

/** Watches the sources and keeps at most one screen to show. */
class ScreenEvents {
 public:
  /**
   * The next outage of the schedule. True, once each, when it is 30 and
   * 10 minutes away.
   *
   * @param left  minutes until it begins; -1: none is known or it is on.
   * @param start the minute it begins (minutes since 1970), to tell one
   *              outage from the next one.
   */
  bool outageNear(int left,uint32_t start) {
    if(left<0||left>30)return false;
    if(start!=start_){start_=start;step_=0;}
    const uint8_t step=left<=10?2:1;
    if(step<=step_)return false;
    step_=step;
    return true;
  }

  /**
   * The mains state. True when it changed between on and off. "Unknown"
   * (after a start, or nothing checks the mains) is never a change.
   */
  bool mainsChanged(Mains mains) {
    if(mains==Mains::Unknown||mains==mains_)return false;
    const bool changed=mains_!=Mains::Unknown;
    mains_=mains;
    return changed;
  }

  /** Ask for `page` because of `event` (kEventOutage or kEventMains). A newer
   *  event takes the place of one that waits. */
  void ask(uint32_t now,Page page,uint8_t event) { page_=page;askedAt_=now;waiting_=event; }

  /** The owner chose a screen (touch, web page): events wait a little. */
  void rest(uint32_t now) { shownAt_=now;resting_=true; }

  /**
   * The screen to show now, if an event asks for one.
   *
   * @param busy something more important is on the screen, such as an
   *             alert; the event waits, but not longer than kEventWaitMs.
   * @param wanted the events chosen now; one switched off while it waits is
   *             dropped.
   */
  bool due(uint32_t now,bool busy,uint8_t wanted,Page& out) {
    if(resting_&&uint32_t(now-shownAt_)>=kEventRestMs)resting_=false;
    if(!(waiting_&wanted)||uint32_t(now-askedAt_)>=kEventWaitMs)waiting_=0;
    if(!waiting_||busy||resting_)return false;
    waiting_=0;
    rest(now);
    out=page_;
    return true;
  }

 private:
  uint32_t start_=0;                // the outage announced last
  uint32_t askedAt_=0,shownAt_=0;   // millis()
  uint8_t step_=0;                  // 1: announced 30 minutes before, 2: also 10
  Mains mains_=Mains::Unknown;
  Page page_=Page::Time;
  uint8_t waiting_=0;               // the event that waits, 0: none
  bool resting_=false;
};
} // namespace uspmini
