#pragma once
#include "MiniAida64Tcp.h"

#if USP_MINI_AIDA64
namespace uspmini {
// Call after alert servicing. Numeric IPv4, zero port disables monitoring.
void aida64Service(bool enabled, IPAddress address, uint16_t port);
void aida64Suspend();
struct Aida64Diagnostics {
  uint32_t frames, retries, ageMs, serviceMaxMs, heapMin;
  bool connected;
};
Aida64Diagnostics aida64Diagnostics();
bool aida64Snapshot(Aida64Sample& out);
}
#endif
