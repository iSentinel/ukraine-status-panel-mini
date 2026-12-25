#pragma once
#include "MiniClockDigits.h"
#include "MiniPowerView.h"
namespace uspmini {
struct PowerBoundary {
  bool valid=false,tomorrow=false,active=false;
  PowerSlot kind=PowerSlot::Unknown;
  uint16_t start=0,end=0,left=0;
};
inline int kyivPowerMinute(int64_t now) {
  if(!powerEpochValid(now))return -1;
  const uint32_t local=uint32_t(now)+uint32_t(kyivOffset(now))*60u;
  return int((local%86400u)/60u);
}
inline bool powerDayReported(const PowerSnapshot& s,bool tomorrow,int64_t now,bool online) {
  if(!powerEpochValid(now)||powerView(s,now,online)!=PowerViewState::Reported)return false;
  const auto date=tomorrow?nextDay(kyivDay(now)):kyivDay(now);
  const auto& d=tomorrow?s.tomorrow:s.today;
  return reportOnlyDay(d,date);
}
// True when the stored plan of today (or of tomorrow) may still be drawn,
// although it may be old or not in force (emergency outages): it came from
// a checked answer and was made for exactly that date. A plan of another
// day is never drawn, so yesterday's plan cannot pass for today's. The
// caller says separately that the data is old or that the plan is off.
inline bool powerDayKept(const PowerSnapshot& s,bool tomorrow,int64_t now) {
  if(!powerEpochValid(now))return false;
  const auto date=tomorrow?nextDay(kyivDay(now)):kyivDay(now);
  return reportOnlyDay(tomorrow?s.tomorrow:s.today,date);
}
/**
 * When the backup plan last changed, in Kyiv time: "13:41" when that was
 * today, "24.12" when it was on another day.
 *
 * @return false when it is not known or the plan is not a backup one.
 */
inline bool powerChangedText(const PowerSnapshot& s,int64_t now,char (&out)[6]) {
  if(!s.backup||!s.changedAt||!powerEpochValid(now))return false;
  const Civil day=kyivDay(s.changedAt);
  if(dateId(day)==dateId(kyivDay(now))){
    writePowerTime(out,unsigned(kyivPowerMinute(s.changedAt)));
    return true;
  }
  writeClockPair(out,unsigned(day.d));
  out[2]='.';
  writeClockPair(out+3,unsigned(day.m));
  return true;
}
inline uint8_t powerProgressPercent(const PowerBoundary& b,int minute) {
  if(!b.valid||!b.active||b.tomorrow||b.end<=b.start||minute<b.start)return 0;
  const unsigned elapsed=minute>=b.end?b.end-b.start:minute-b.start;
  return uint8_t(elapsed*100u/(b.end-b.start));
}
struct PowerUiUpdate { bool minute,colon,timeline; };
inline PowerUiUpdate powerUiUpdate(bool full,int second,int previous,int marker,int oldMarker) {
  return {full||(second<0)!=(previous<0)||(second>=0&&second/60!=previous/60),
          full||second!=previous,full||marker!=oldMarker};
}
}
