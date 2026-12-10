#pragma once
#include "MiniPowerSnapshot.h"
namespace uspmini {
enum class PowerViewState : uint8_t { Unknown, Reported, Stale };
// Bounded UTC domain before arithmetic or calendar conversion.
inline bool powerEpochValid(int64_t epoch){
  return epoch>=1577836800LL&&epoch<4102444800LL;
}
inline PowerViewState powerView(const PowerSnapshot& s,int64_t now,bool online) {
  if(!powerEpochValid(now)||!powerEpochValid(s.snapshotAt)||
     !powerEpochValid(s.operatorAt)||!s.matchingSummary||!s.reportedPlan)return PowerViewState::Unknown;
  if(!online||!s.fresh||!recent(s.snapshotAt,now,2700)||
     !recent(s.operatorAt,now,2700)||s.today.date!=dateId(kyivDay(now)))
    return PowerViewState::Stale;
  return PowerViewState::Reported;
}
// Report-only schedules cannot represent independently confirmed mains state.
inline bool reportOnlyDay(const PowerDay& d,Civil expected){
  return validCivil(expected)&&d.date==dateId(expected)&&validDay(d)&&
      !d.confirmed&&!transitionDay(expected);
}
inline int powerMarkerMinute(PowerViewState state, int secondOfDay) {
  if (state != PowerViewState::Reported || secondOfDay < 0 || secondOfDay >= 86400) return -1;
  return secondOfDay / 60;
}
}
