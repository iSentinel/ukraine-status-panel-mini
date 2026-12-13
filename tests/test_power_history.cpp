// Offline checks with synthetic measurements only.
#include "MiniPowerHistory.h"
#include <cassert>
#include <cstdio>
using namespace uspmini;

int main(){
  const auto on=MeterSample::On, low=MeterSample::Low;
  const auto lost=MeterSample::NoReply, blank=MeterSample::Empty;
  assert(measuredPower(false,0)==lost&&measuredPower(false,231)==lost);
  assert(measuredPower(true,0)==low&&measuredPower(true,49.9f)==low);
  assert(measuredPower(true,50)==on&&measuredPower(true,401)==lost);
  PowerDay plan{};
  plan.count=3;
  plan.slots[0]={0,120,PowerSlot::NotPlanned};
  plan.slots[1]={120,360,PowerSlot::Off};
  plan.slots[2]={420,480,PowerSlot::Possible};
  assert(comparePower(plannedAt(&plan,119),on)==PlanMatch::Same);
  assert(comparePower(plannedAt(&plan,119),low)==PlanMatch::Different);
  assert(comparePower(plannedAt(&plan,120),on)==PlanMatch::Different);
  assert(comparePower(plannedAt(&plan,359),low)==PlanMatch::Same);
  assert(comparePower(plannedAt(&plan,120),lost)==PlanMatch::Unknown);
  assert(comparePower(plannedAt(&plan,120),blank)==PlanMatch::Unknown);
  assert(comparePower(plannedAt(&plan,360),low)==PlanMatch::Unknown);
  assert(comparePower(plannedAt(&plan,420),on)==PlanMatch::Unknown);
  assert(comparePower(plannedAt(nullptr,120),low)==PlanMatch::Unknown);

  MainsWatch host;
  assert(hostEstimate(false,host.state(0,120000),true)==blank);
  host.note(true,0);
  assert(hostEstimate(true,host.state(0,120000),true)==on);
  for(unsigned t=15000;t<120000;t+=15000){
    host.note(false,t);
    assert(hostEstimate(false,host.state(t,120000),true)==lost);
  }
  host.note(false,120000);
  assert(hostEstimate(false,host.state(120000,120000),false)==blank);
  assert(hostEstimate(false,host.state(120000,120000),true)==low);
  assert(hostEstimate(false,host.state(300000,120000),true)==blank);
  host.note(true,315000);
  assert(hostEstimate(true,host.state(315000,120000),true)==on);

  PowerHistory history;
  const int64_t start=dayIndex({2026,12,13})*86400-2*3600;
  const uint32_t day=20261213;
  history.record(0,on);
  assert(history.date==0);
  for(int i=0;i<288;++i)history.record(start+300*i,MeterSample(i%4));
  for(int i=0;i<288;++i)assert(history.at(day,i)==MeterSample(i%4));
  assert(history.at(day,-1)==blank&&history.at(day,288)==blank);
  assert(history.at(day+1,287)==blank);
  history.record(start+86400,on);
  assert(history.at(day+1,0)==on&&history.at(day+1,287)==blank);
  history.record(start+86420,lost);
  assert(history.at(day+1,0)==lost);
  history.record(start+86430,on);
  assert(history.at(day+1,0)==on);
  history.record(start+86400+900,low);
  assert(history.at(day+1,2)==blank&&history.at(day+1,3)==low);
  history.record(start+86400+300,on);
  assert(history.at(day+1,3)==blank);
  history.clear();
  assert(history.at(day+1,1)==blank);
  history.record(dayIndex({2026,10,25})*86400,on);
  history.record(dayIndex({2026,3,29})*86400,on);
  assert(history.date==0);
  printf("PASS: schedule vs Shelly, %zu bytes, 288 bins\n",sizeof(history));
}
