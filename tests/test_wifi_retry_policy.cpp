#include <cassert>
#include <cstdio>
#include "MiniWifiRetryPolicy.h"

int main() {
  uspmini::WifiRetryPolicy p;
  p.start(100, 12000);
  assert(!p.expired(12099));
  assert(p.expired(12100));
  assert(!p.extendDhcp(12100, false));
  assert(p.extendDhcp(12100, true));
  assert(!p.expired(42099));
  assert(p.expired(42100));
  assert(!p.extendDhcp(42100, true));
  p.retryLater(42100);
  assert(p.deadline == 57100);
  p.retryLater(57100);
  assert(p.deadline == 87100);
  p.connected();
  p.retryLater(87100);
  assert(p.deadline == 102100);
  p.start(0xfffffff0u, 32);
  assert(!p.expired(15));
  assert(p.expired(16));
  assert(p.extendDhcp(16, true));
  p.start(100, 10);
  assert(p.extendDhcp(110, true));
  std::puts("Wi-Fi retry policy: 14 assertions PASS");
}
