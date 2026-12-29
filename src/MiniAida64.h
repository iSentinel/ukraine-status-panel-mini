#pragma once
#include "MiniAida64Tcp.h"
#include "MiniAida64Display.h"

#if USP_MINI_AIDA64
namespace uspmini {
// Call after alert servicing. Numeric IPv4, zero port disables monitoring.
void aida64Service(bool enabled, const IPAddress& address, uint16_t port);
void aida64Suspend();
// Closes the connection for a moment when less than `need` bytes are free
// before a download. aida64Service() opens it again.
void aida64MakeWay(uint32_t need);
struct Aida64Diagnostics {
  uint32_t frames, retries, ageMs, serviceMaxMs, heapMin;
  uint32_t retryInMs;
  Aida64Problem problem;
  bool connected;
};
Aida64Diagnostics aida64Diagnostics();
}
#endif
