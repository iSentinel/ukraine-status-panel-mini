#include "MiniTouch.h"
#include "MiniRotation.h"
#include <cassert>
#include <cstdio>

using namespace uspmini;

static ScreenAction feed(TouchPolicy& p,uint32_t& now,uint32_t raw,unsigned samples) {
  ScreenAction action=ScreenAction::None;
  for(unsigned i=0;i<samples;++i) {
    const auto a=p.sample(now,raw);
    now+=20;
    if(a!=ScreenAction::None){assert(action==ScreenAction::None);action=a;}
  }
  return action;
}
int main() {
  TouchPolicy p;
  uint32_t now=0xfffffff0u;
  assert(feed(p,now,1000,32)==ScreenAction::None && p.ready());
  assert(feed(p,now,800,15)==ScreenAction::None);
  assert(feed(p,now,1000,6)==ScreenAction::Next);
  assert(feed(p,now,1000,20)==ScreenAction::None);
  assert(feed(p,now,800,65)==ScreenAction::None);
  assert(feed(p,now,1000,6)==ScreenAction::First);
  assert(feed(p,now,800,300)==ScreenAction::None);
  assert(feed(p,now,1000,6)==ScreenAction::None);
  assert(feed(p,now,800,2)==ScreenAction::None);
  assert(feed(p,now,1000,6)==ScreenAction::None);
  assert(feed(p,now,800,20)==ScreenAction::None);
  now+=1000; // blocked loop: do not turn an incomplete gesture into an action
  assert(feed(p,now,1000,32)==ScreenAction::None);
  assert(p.ready());
  assert(p.sample(now,0)==ScreenAction::None && !p.ready());
  Rotation r;
  const uint16_t mask=kWeatherPageMask|kPowerPageMask|kAlertPageMask;
  assert(r.update(0,mask,15,false)==Page::Weather);
  assert(r.update(1000,mask,15,false,ScreenAction::Next)==Page::Power);
  assert(r.update(2000,mask,15,false,ScreenAction::Next)==Page::Alert);
  assert(r.update(3000,mask,15,true,ScreenAction::First)==Page::Alert);
  assert(r.update(4000,mask,15,true,ScreenAction::Next)==Page::Alert);
  assert(r.update(5000,mask,15,false)==Page::Weather);
  assert(r.update(6000,mask,15,false,ScreenAction::Next)==Page::Power);
  assert(r.update(7000,mask,15,false,ScreenAction::First)==Page::Weather);
  assert(r.update(21999,mask,15,false)==Page::Weather);
  assert(r.update(22000,mask,15,false)==Page::Power);
  std::puts("PASS: touch calibration, debounce, hold, rollover, gap and rotation");
}
