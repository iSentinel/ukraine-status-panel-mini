#pragma once
// Which outage plan stays on the panel when a new answer brings none, and
// when a new day begins.
#include <initializer_list>
#include "MiniPowerCalendar.h"
#include "MiniPowerSnapshot.h"
namespace uspmini {
/** The plan of the day `date` (see dateId()) in `s`, or nullptr when there is none. */
inline const PowerDay* storedPowerDay(const PowerSnapshot& s,uint32_t date){
  if(s.today.count&&s.today.date==date)return &s.today;
  if(s.tomorrow.count&&s.tomorrow.date==date)return &s.tomorrow;
  return nullptr;
}

/**
 * Keep the days known from the answer before the new one: those the new
 * answer says nothing about, or both when the operator's data in it is
 * older than the data before. Only for an answer that is old or whose plan
 * is not in force (emergency outages): a current plan is taken as it is.
 * Both answers are of the same group: another group starts from nothing
 * (MiniClient::setPower()).
 */
inline void keepPowerPlan(PowerSnapshot& next,const PowerSnapshot& before){
  if(next.fresh&&next.reportedPlan)return;
  const bool older=next.operatorAt<before.operatorAt;
  for(PowerDay* day:{&next.today,&next.tomorrow}){
    if(day->count&&!older)continue;
    if(const auto* stored=storedPowerDay(before,day->date))*day=*stored;
  }
}

/**
 * True while a plan of the backup source is current (45 minutes, as for any
 * plan). An old answer of the main source does not replace it.
 */
inline bool backupPlanHolds(const PowerSnapshot& s,int64_t now){
  return s.backup&&recent(s.snapshotAt,now,2700);
}

/**
 * True when a good answer of the main source has no plan for today. This is
 * not "power all day": the source may just not know the plan. During
 * emergency outages no plan is expected, so that is not such an answer.
 */
inline bool noPlanToday(const PowerSnapshot& s){
  return s.fresh&&s.matchingSummary&&!s.emergency&&!s.today.count;
}

/**
 * True when the plan of the backup source stays on the panel after the
 * answer `next` of the main source: `next` is not a good one, or it has no
 * plan for today while the backup source has one.
 */
inline bool backupPlanStays(const PowerSnapshot& next,const PowerSnapshot& before,int64_t now){
  if(!backupPlanHolds(before,now))return false;
  if(noPlanToday(next))return storedPowerDay(before,next.today.date)!=nullptr;
  return !next.fresh||!next.matchingSummary;
}

/**
 * After midnight in Kyiv the plan received for "tomorrow" becomes the plan
 * of today, so the screen does not stay empty until the next answer.
 *
 * The age of the answer stays as it was, on purpose. The operator published
 * this plan for this very date, so while the answer is within the usual 45
 * minutes the countdown goes on over midnight. Then the plan is marked old.
 *
 * @return true when the plan was moved and the screen has to be drawn again.
 */
inline bool startPowerDay(PowerSnapshot& s,int64_t now){
  const auto today=dateId(kyivDay(now));
  if(s.today.date==today||!s.tomorrow.count||s.tomorrow.date!=today)return false;
  s.today=s.tomorrow;
  s.tomorrow=PowerDay{};
  return true;
}
}
