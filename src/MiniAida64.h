#pragma once
#include "MiniAida64Tcp.h"
#include "MiniAida64Display.h"

#if USP_MINI_AIDA64
namespace uspmini {
// Call after alert servicing. Numeric IPv4, zero port disables monitoring.
void aida64Service(bool enabled, const IPAddress& address, uint16_t port);
void aida64Suspend();
struct Aida64Diagnostics {
  uint32_t frames, retries, ageMs, serviceMaxMs, heapMin;
  uint32_t retryInMs;
  Aida64Problem problem;
  bool connected;
};
Aida64Diagnostics aida64Diagnostics();
}
#endif
