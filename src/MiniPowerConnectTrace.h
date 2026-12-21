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
  void enterTcp(uint32_t now) {
    beforeMs = now - beforeMs;
    tcpMs = now;
    stage = Tcp;
  }
  void leaveTcp(uint32_t now, bool success) {
    tcpMs = now - tcpMs;
    if (success) {
      stage = AfterTcp;
      afterMs = now;
    }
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
