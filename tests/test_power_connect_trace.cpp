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
  t.enterTcp(110);
  t.leaveTcp(8110, false);
  t.finish(8111);
  assert(t.stage == Trace::Tcp && t.tcpMs == 8000 && t.afterMs == 0);

  t.begin(UINT32_MAX - 9);
  t.enterTcp(UINT32_MAX - 4);
  t.leaveTcp(5, true);
  t.finish(15005);
  assert(t.stage == Trace::AfterTcp);
  assert(t.beforeMs == 5 && t.tcpMs == 10 && t.afterMs == 15000);

  t = Trace{};
  assert(t.stage == Trace::Idle && !t.beforeMs && !t.tcpMs && !t.afterMs);
}
