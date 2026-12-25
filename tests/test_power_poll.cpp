// Host coverage for scheduling the two-stage power download.
#include "MiniPowerPoll.h"
#include <cassert>
#include <cstdio>

using namespace uspmini;

static void checkBackoff(int status,uint32_t delay) {
  PowerPoll poll;
  unsigned checks=0;
  auto ready=[&](){++checks;return true;};
  const uint32_t start=UINT32_MAX-100;
  assert(poll.nextIf(start,ready)==PowerRequest::Summary);
  assert(poll.nextIf(start,ready)==PowerRequest::None);
  assert(poll.finish(PowerRequest::Summary,start,false,status));
  for(uint32_t ms=0;ms<delay;++ms)
    assert(poll.nextIf(start+ms,ready)==PowerRequest::None);
  assert(checks==1);
  assert(poll.nextIf(start+delay,ready)==PowerRequest::Summary);
  assert(checks==2);
}

static void checkBlockedGroup() {
  PowerPoll poll;
  const uint32_t start=UINT32_MAX-5000;
  assert(poll.next(start,true,true,false)==PowerRequest::Summary);
  assert(poll.finish(PowerRequest::Summary,start,true,200));
  unsigned checks=0;
  auto blocked=[&](){++checks;return false;};
  assert(poll.nextIf(start+1999,blocked)==PowerRequest::None);
  assert(checks==0);
  assert(poll.nextIf(start+2000,blocked)==PowerRequest::None);
  assert(poll.groupNext()&&checks==1);
  assert(poll.nextIf(start+15000,blocked)==PowerRequest::None);
  assert(!poll.groupNext()&&checks==1);
  assert(poll.next(start+74999,true,true,false)==PowerRequest::None);
  assert(poll.next(start+75000,true,true,false)==PowerRequest::Summary);
}

static void checkRefresh() {
  PowerPoll poll;
  assert(poll.next(0,false,true,false)==PowerRequest::None);
  assert(poll.next(0,true,true,true)==PowerRequest::None);
  assert(poll.next(0,true,false,false)==PowerRequest::None);
  assert(poll.next(0,true,true,false)==PowerRequest::Summary);
  assert(poll.finish(PowerRequest::Summary,100,true,200));
  assert(poll.next(2100,true,true,false)==PowerRequest::Group);
  assert(poll.finish(PowerRequest::Group,3000,true,200));
  unsigned checks=0;
  auto ready=[&](){++checks;return true;};
  for(uint32_t now=3000;now<903000;++now)
    assert(poll.nextIf(now,ready)==PowerRequest::None);
  assert(checks==0);
  assert(poll.nextIf(903000,ready)==PowerRequest::Summary);
  assert(checks==1);
}

// A source that stays silent is given a longer pause, never a shorter one,
// and a good answer is not held back by it.
static void checkLongerPause() {
  PowerPoll poll;
  assert(poll.next(0,true,true,false)==PowerRequest::Summary);
  assert(poll.finish(PowerRequest::Summary,0,false,-1,600000));
  assert(poll.next(599999,true,true,false)==PowerRequest::None);
  assert(poll.next(600000,true,true,false)==PowerRequest::Summary);
  assert(poll.finish(PowerRequest::Summary,600000,false,429,300000));
  assert(poll.next(1199999,true,true,false)==PowerRequest::None);
  assert(poll.next(1200000,true,true,false)==PowerRequest::Summary);
  assert(poll.finish(PowerRequest::Summary,1200000,true,200,600000));
  assert(poll.next(1202000,true,true,false)==PowerRequest::Group);
}

int main() {
  checkBackoff(-1,300000);
  checkBackoff(403,600000);
  checkBackoff(429,600000);
  checkBlockedGroup();
  checkRefresh();
  checkLongerPause();
  std::puts("PASS: power readiness, group expiry, cooldowns and rollover");
}
