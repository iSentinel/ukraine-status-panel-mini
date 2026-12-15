#pragma once
#include "MiniPowerUiModel.h"
#include "MiniShelly.h"
#include "MiniSvitlobot.h"
#include <string.h>

namespace uspmini {
// One observation per five-minute bin, never interpolated across missing polls.
enum class MeterSample : uint8_t { Empty, NoReply, Low, On };
// A reply is only a proxy for mains. Failed pings before the configured
// timeout, network loss and checks at boot cannot demonstrate an outage.
inline MeterSample hostEstimate(bool reply,Mains filtered,bool wifi) {
  if(!wifi||filtered==Mains::Unknown)return MeterSample::Empty;
  if(reply&&filtered==Mains::On)return MeterSample::On;
  return filtered==Mains::Off?MeterSample::Low:MeterSample::NoReply;
}

enum class PlanMatch : uint8_t { Unknown, Same, Different };

inline MeterSample measuredPower(bool received,float volts) {
  if(!received||!plausibleVoltage(volts))return MeterSample::NoReply;
  return volts>=kMainsMinVolts?MeterSample::On:MeterSample::Low;
}

inline PlanMatch comparePower(PowerSlot plan,MeterSample fact) {
  if((fact!=MeterSample::On&&fact!=MeterSample::Low)||
     (plan!=PowerSlot::Off&&plan!=PowerSlot::NotPlanned))return PlanMatch::Unknown;
  return (plan==PowerSlot::Off)==(fact==MeterSample::Low)?PlanMatch::Same:PlanMatch::Different;
}

// The caller must supply a fresh validated plan. Gaps remain unknown.
inline PowerSlot plannedAt(const PowerDay* day,int minute) {
  if(day)for(unsigned i=0;i<day->count;++i){
    const auto& slot=day->slots[i];
    if(minute>=slot.start&&minute<slot.end)return slot.kind;
  }
  return PowerSlot::Unknown;
}

struct PowerHistory {
  static constexpr int minutes=5, bins=1440/minutes;
  uint32_t date=0;
  uint16_t latest=0;
  uint8_t samples[bins/4]{};

  void clear(){
    date=0;
    latest=0;
    memset(samples,0,sizeof(samples));
  }
  void record(int64_t epoch,MeterSample sample){
    if(!powerEpochValid(epoch))return;
    const auto day=kyivDay(epoch);
    // As with the schedule, do not paint an ambiguous 23/25-hour day.
    if(transitionDay(day))return;
    const int minute=kyivPowerMinute(epoch);
    if(date!=dateId(day)||minute<latest){
      clear();
      date=dateId(day);
    }
    latest=uint16_t(minute);
    const int bin=minute/minutes, shift=(bin%4)*2;
    auto& cell=samples[bin/4];
    cell=uint8_t((cell&~(3u<<shift))|(unsigned(sample)<<shift));
  }
  MeterSample at(uint32_t day,int bin) const {
    if(!date||day!=date||bin<0||bin>=bins||bin>latest/minutes)return MeterSample::Empty;
    return MeterSample((samples[bin/4]>>((bin%4)*2))&3);
  }
};
static_assert(sizeof(PowerHistory)<=80,"daily Shelly history budget");
} // namespace uspmini
