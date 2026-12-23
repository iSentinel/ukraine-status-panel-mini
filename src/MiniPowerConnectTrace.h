#pragma once
#include <stdint.h>

namespace uspmini {
// One synchronous ESP8266 power request. No additional network probes.
// Before TCP includes name resolution, after TCP includes TLS setup.
struct PowerConnectTrace {
  enum Stage : uint8_t { Idle, BeforeTcp, Tcp, AfterTcp };
  Stage stage = Idle;
  uint32_t beforeMs = 0, tcpMs = 0, afterMs = 0;

  void begin(uint32_t now) {
    stage = BeforeTcp;
    beforeMs = now;
    tcpMs = afterMs = 0;
  }
  // The transport timeout already excludes setup before begin().
  // Charge name resolution once, keeping BeforeTcp if no time remains.
  uint32_t enterTcp(uint32_t now, uint32_t remaining) {
    if (uint32_t(now - beforeMs) >= remaining) return 0;
    beforeMs = now - beforeMs;
    tcpMs = now;
    stage = Tcp;
    return remaining - beforeMs;
  }
  void leaveTcp(uint32_t now, bool success) {
    tcpMs = now - tcpMs;
    if (success) {
      stage = AfterTcp;
      afterMs = now;
    }
  }
  static uint32_t connectRemaining(uint32_t now, uint32_t start, uint32_t budget) {
    const uint32_t elapsed = now - start;
    return elapsed < budget ? budget - elapsed : 0;
  }
  void finish(uint32_t now) {
    if (stage == BeforeTcp) beforeMs = now - beforeMs;
    if (stage == AfterTcp) afterMs = now - afterMs;
  }
};

#ifdef USP_POWER_CONNECT_TRACE
extern PowerConnectTrace powerConnectTrace;
#endif
}  // namespace uspmini
