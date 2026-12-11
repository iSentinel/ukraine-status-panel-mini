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
enum class PowerTitle:uint8_t { NoData,Stale,Countdown,DoneToday,NoOutages,Incomplete };

/**
 * Choose the message for the top line of the power card.
 *
 * An empty list for tomorrow means "not published yet": the server sends
 * the same empty list before the plan is out. So "no outages" is promised
 * only when tomorrow's list has entries and none of them is an outage.
 * A plan with a gap (time the operator said nothing about) never gets a
 * "no outages" or "no more today" line: it says "plan incomplete" instead.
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
    if(!s||state!=PowerViewState::Reported||!powerDayReported(*s,false,now,true))
        return PowerTitle::NoData;
    if(b.valid)return PowerTitle::Countdown;
    // No outage is coming in the known plan: is the rest of today covered?
    const int minute=kyivPowerMinute(now);
    if(minute<0||!coveredFrom(s->today,unsigned(minute)))return PowerTitle::Incomplete;
    const bool tomorrowKnown=s->tomorrow.count>0&&powerDayReported(*s,true,now,true);
    if(!tomorrowKnown||!coveredFrom(s->tomorrow,0))return PowerTitle::DoneToday;
    return PowerTitle::NoOutages;
}
}
