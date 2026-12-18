#pragma once
#include <stdint.h>
#include <stdio.h>
#include "MiniFlashText.h"   // USP_SNPRINTF(): format texts stay in flash
namespace uspmini {
struct ClockLayout { int x, y, mainSize, tailSize; };
inline ClockLayout clockLayout(uint8_t format,int mainSize,int tailSize,int baseline) {
  if(format==1) mainSize=mainSize>4?4:mainSize;
  if(format!=2)tailSize=mainSize;
  const int width=30*mainSize+(format==0?0:18*tailSize);
  return {(240-width)/2,baseline-8*mainSize,mainSize,tailSize};
}
inline void formatDate(char (&out)[16],uint8_t format,unsigned day,unsigned month,unsigned year) {
  if(format==0)USP_SNPRINTF(out,sizeof(out),"%02u.%02u",day%100,month%100);
  else if(format==1)USP_SNPRINTF(out,sizeof(out),"%02u.%02u.%02u",day%100,month%100,year%100);
  else USP_SNPRINTF(out,sizeof(out),"%02u.%02u.%04u",day%100,month%100,year%10000);
}
// Local observation only, not the official start time. Monotonic across
// millis wrap as long as service runs at least once each wrap interval.
class AlertDuration {
 public:
  void update(bool active,uint16_t region,uint32_t now) {
    if(!active || !running_ || region!=region_) {
      seconds_=0; remainder_=0; running_=active; region_=region; at_=now;return;
    }
    const uint32_t delta=now-at_;
    at_=now;
    const uint32_t fraction=delta%1000+remainder_;
    const uint32_t add=delta/1000+fraction/1000;
    remainder_=fraction%1000;
    seconds_=add>UINT32_MAX-seconds_?UINT32_MAX:seconds_+add;
  }
  uint32_t seconds()const{return seconds_;}
 private:
  uint32_t at_=0,seconds_=0;
  uint16_t remainder_=0,region_=0;
  bool running_=false;
};
inline void formatDuration(char (&out)[16],uint32_t seconds) {
  if(seconds>=360000)snprintf(out,sizeof(out),"99:59:59+");
  else USP_SNPRINTF(out,sizeof(out),"%02u:%02u:%02u",unsigned(seconds/3600),unsigned(seconds/60%60),unsigned(seconds%60));
}
}
