#pragma once
#include "MiniPowerUiModel.h"
namespace uspmini {
// Display only. The selected slot index is retained for contiguous merging.
inline PowerBoundary nextDisplayPowerBoundary(const PowerSnapshot& s,
                                               int64_t now,bool online){
    const int minute=kyivPowerMinute(now);
    if(minute<0)return {};
    for(unsigned day=0;day<2;++day){
        if(!powerDayReported(s,day!=0,now,online))return {};
        const auto& d=day?s.tomorrow:s.today;
        for(unsigned i=0;i<d.count;++i){
            const auto& v=d.slots[i];
            if(v.kind!=PowerSlot::Off&&v.kind!=PowerSlot::Possible)continue;
            if(!day&&v.end<=minute)continue;
            unsigned first=i,last=i;
            while(first&&d.slots[first-1].kind==v.kind&&
                  d.slots[first-1].end==d.slots[first].start)--first;
            while(last+1<d.count&&d.slots[last+1].kind==v.kind&&
                  d.slots[last].end==d.slots[last+1].start)++last;
            const auto start=d.slots[first].start;
            uint16_t end=d.slots[last].end;
            if(!day&&end==1440&&powerDayReported(s,true,now,online)){
                uint16_t extension=0;
                for(unsigned j=0;j<s.tomorrow.count;++j){
                    const auto& next=s.tomorrow.slots[j];
                    if(next.kind!=v.kind||next.start!=extension)break;
                    extension=next.end;
                }
                end=uint16_t(1440+extension);
            }
            const bool active=!day&&v.start<=minute;
            const int left=day?1440-minute+start:active?end-minute:start-minute;
            return {true,day!=0,active,v.kind,start,end,uint16_t(left)};
        }
    }
    return {};
}

// What the top line of the power card has to say.
// CountdownGap: the countdown goes to an outage of the plan, but the plan
// has a gap before it, so another outage may come first ("known outage
// in"). CountdownPlanEnd: an outage goes on and the plan says nothing
// about the time right after it, so its end is only the end of what is
// known ("plan ends in").
// Emergency: the operator reports emergency outages, so the hourly plan
// is not in force. EmergencyUntil: the same, and the server names the
// expected return of power (shown instead of the countdown).
// Unsure: today's plan is known, but the source does not confirm that it
// is in force. Waiting: the operator has not published today's plan yet.
enum class PowerTitle:uint8_t { NoData,Stale,Countdown,DoneToday,NoOutages,Incomplete,
                                CountdownGap,CountdownPlanEnd,Emergency,EmergencyUntil,Unsure,Waiting };

/**
 * True when a fresh, checked answer says the group is under emergency
 * outages right now. The same age limits as for a plan (45 minutes).
 */
inline bool powerEmergency(const PowerSnapshot& s,int64_t now,bool online){
    return online&&s.emergency&&s.fresh&&s.matchingSummary&&powerEpochValid(now)&&
        recent(s.snapshotAt,now,2700)&&recent(s.operatorAt,now,2700);
}

/**
 * Kyiv minute of the day when the power is expected back, or -1 when the
 * server gave no time, the time has passed or it is more than a day away.
 */
inline int powerRestoreMinute(const PowerSnapshot& s,int64_t now){
    if(!powerEpochValid(now)||s.restoreAt<=now||s.restoreAt-now>86400)return -1;
    return kyivPowerMinute(s.restoreAt);
}

/** True when the plan says something about `minute` of the day. */
inline bool coveredAt(const PowerDay& d,unsigned minute){
    return minute<1440&&coveredBetween(d,minute,minute+1);
}

/**
 * True when the plan has no gap from `minute` (today) up to the start of
 * the coming outage `b`, which may be tomorrow.
 */
inline bool coveredUntil(const PowerSnapshot& s,unsigned minute,const PowerBoundary& b){
    if(!b.tomorrow)return coveredBetween(s.today,minute,b.start);
    return coveredFrom(s.today,minute)&&coveredBetween(s.tomorrow,0,b.start);
}

/**
 * True when the plan says what comes right after the running outage `b`
 * ends. An end of 1440 or later is in tomorrow's plan, which must be known.
 */
inline bool knownAfter(const PowerSnapshot& s,int64_t now,const PowerBoundary& b){
    if(b.end<1440)return coveredAt(s.today,b.end);
    const bool tomorrow=s.tomorrow.count>0&&powerDayReported(s,true,now,true);
    return tomorrow&&coveredAt(s.tomorrow,unsigned(b.end-1440));
}

/** Countdown title for the coming or running outage `b`. */
inline PowerTitle countdownTitle(const PowerSnapshot& s,int64_t now,int minute,
                                 const PowerBoundary& b){
    if(b.active)return knownAfter(s,now,b)?PowerTitle::Countdown:PowerTitle::CountdownPlanEnd;
    return coveredUntil(s,unsigned(minute),b)?PowerTitle::Countdown:PowerTitle::CountdownGap;
}

/**
 * True while the operator has not published today's plan (45 minutes after
 * the answer that said so) and none is known from before. An answer of
 * yesterday says nothing about today.
 */
inline bool powerAwaited(const PowerSnapshot& s,int64_t now){
    return s.waiting&&recent(s.snapshotAt,now,2700)&&
        dateId(kyivDay(s.snapshotAt))==dateId(kyivDay(now))&&
        (!powerDayKept(s,false,now)||!s.today.count);
}

/** Title when no plan is in force: today's plan may still be on the screen. */
inline PowerTitle keptPlanTitle(const PowerSnapshot* s,int64_t now){
    if(!s)return PowerTitle::NoData;
    if(!powerDayKept(*s,false,now)||!s->today.count)
        return powerAwaited(*s,now)?PowerTitle::Waiting:PowerTitle::NoData;
    const bool current=!s->reportedPlan&&s->fresh&&s->matchingSummary&&
        recent(s->snapshotAt,now,2700)&&recent(s->operatorAt,now,2700);
    return current?PowerTitle::Unsure:PowerTitle::Stale;
}

/**
 * Choose the message for the top line of the power card.
 *
 * An empty list for tomorrow means "not published yet": the server sends
 * the same empty list before the plan is out. So "no outages" is promised
 * only when tomorrow's list has entries and none of them is an outage.
 * A plan with a gap (time the operator said nothing about) never gets a
 * "no outages" or "no more today" line: it says "plan incomplete" instead.
 * A countdown across a gap is marked too (see PowerTitle).
 *
 * @param s      last received plan, or nullptr.
 * @param state  overall state of the plan.
 * @param now    current UTC time in seconds.
 * @param b      next outage found by nextDisplayPowerBoundary().
 * @return the message to show.
 */
inline PowerTitle powerTitle(const PowerSnapshot* s,PowerViewState state,
                             int64_t now,const PowerBoundary& b){
    if(state==PowerViewState::Stale)return PowerTitle::Stale;
    if(s&&powerEmergency(*s,now,true))
        return powerRestoreMinute(*s,now)>=0?PowerTitle::EmergencyUntil:PowerTitle::Emergency;
    if(!s||state!=PowerViewState::Reported||!powerDayReported(*s,false,now,true))
        return keptPlanTitle(s,now);
    const int minute=kyivPowerMinute(now);
    if(minute<0)return PowerTitle::Incomplete;
    if(b.valid)return countdownTitle(*s,now,minute,b);
    // No outage is coming in the known plan: is the rest of today covered?
    if(!coveredFrom(s->today,unsigned(minute)))return PowerTitle::Incomplete;
    const bool tomorrowKnown=s->tomorrow.count>0&&powerDayReported(*s,true,now,true);
    if(!tomorrowKnown||!coveredFrom(s->tomorrow,0))return PowerTitle::DoneToday;
    return PowerTitle::NoOutages;
}
}
