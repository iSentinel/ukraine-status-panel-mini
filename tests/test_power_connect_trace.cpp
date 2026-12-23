#include <cassert>
#include "MiniPowerConnectTrace.h"

int main() {
  using Trace = uspmini::PowerConnectTrace;
  Trace t;
  assert(t.stage == Trace::Idle);
  t.begin(10);
  t.finish(50);
  assert(t.stage == Trace::BeforeTcp && t.beforeMs == 40);
  assert(t.tcpMs == 0 && t.afterMs == 0);

  t.begin(100);
  assert(t.enterTcp(110, 8010) == 8000);
  t.leaveTcp(8110, false);
  t.finish(8111);
  assert(t.stage == Trace::Tcp && t.tcpMs == 8000 && t.afterMs == 0);

  t.begin(UINT32_MAX - 9);
  assert(t.enterTcp(UINT32_MAX - 4, 8000) == 7995);
  t.leaveTcp(5, true);
  t.finish(15005);
  assert(t.stage == Trace::AfterTcp);
  assert(t.beforeMs == 5 && t.tcpMs == 10 && t.afterMs == 15000);

  t.begin(10);
  assert(t.enterTcp(8009, 8000) == 1);
  t.begin(10);
  assert(t.enterTcp(8010, 8000) == 0);
  t.finish(8011);
  assert(t.stage == Trace::BeforeTcp && t.beforeMs == 8001 && !t.tcpMs);
  t.begin(UINT32_MAX - 2);
  assert(t.enterTcp(5, 7) == 0);
  t.finish(6);
  assert(t.beforeMs == 9 && t.stage == Trace::BeforeTcp);
  t.begin(20);
  assert(t.enterTcp(20, 0) == 0);

  // DNS gets the initial budget minus setup, including across rollover.
  assert(Trace::connectRemaining(100, 100, 8000) == 8000);
  assert(Trace::connectRemaining(0, UINT32_MAX, 8000) == 7999);
  assert(Trace::connectRemaining(100, 100, 0) == 0);
  // TLS shares the original request clock, including setup, DNS and TCP.
  assert(Trace::connectRemaining(1100, 100, 8000) == 7000);
  assert(Trace::connectRemaining(8099, 100, 8000) == 1);
  assert(Trace::connectRemaining(8100, 100, 8000) == 0);
  assert(Trace::connectRemaining(16000, 100, 8000) == 0);
  assert(Trace::connectRemaining(5, UINT32_MAX - 4, 8000) == 7990);

  t = Trace{};
  assert(t.stage == Trace::Idle && !t.beforeMs && !t.tcpMs && !t.afterMs);
}
