// Host-only timeline for ESP32 station bits and delayed Arduino callbacks.
// The retry decision is real. The radio and event ordering are model inputs.
#include <cstdio>
#include "MiniWifiRetryPolicy.h"

namespace {
using uspmini::LinkStep;
using uspmini::SteadyLinkRetry;

struct Station {
  bool associated = false, hasIp = false;
  unsigned disconnects = 0;
  bool ready() const { return associated && hasIp; }

  // Model STAClass::reconnect() in arduino-esp32 3.3.13, success path.
  void reconnect() {
    if (associated) {
      ++disconnects;
      associated = hasIp = false;
    }
  }
};

bool nearRetry(uint32_t start, bool eventDelivered, bool sampleLive, bool withIp) {
  Station sta;
  SteadyLinkRetry retry;
  if (retry.step(start, false, false, 1) != LinkStep::None) return false;
  sta.associated = true;
  sta.hasIp = withIp;
  const bool hint = sampleLive ? sta.associated : eventDelivered;
  const auto step = retry.step(start + 10000, sta.ready(), hint, 1);
  if (step == LinkStep::Again) sta.reconnect();
  if (sta.associated) sta.hasIp = true;  // normal DHCP completion 100 ms later
  const auto next = retry.step(start + 10100, sta.ready(), sta.associated, 1);
  std::printf("start=%u callback=%d live=%d hadIp=%d disconnects=%u ready=%d\n",
              unsigned(start), eventDelivered, sampleLive, withIp, sta.disconnects, sta.ready());
  const bool uninterrupted = eventDelivered || sampleLive || withIp;
  return sta.ready() == uninterrupted && sta.disconnects == unsigned(!uninterrupted)
         && next == LinkStep::None;
}

bool controls(uint32_t start) {
  SteadyLinkRetry down, dhcp;
  return down.step(start, false, false, 1) == LinkStep::None
         && down.step(start + 10000, false, false, 1) == LinkStep::Again
         && dhcp.step(start, false, true, 1) == LinkStep::None
         && dhcp.step(start + 29999, false, true, 1) == LinkStep::None
         && dhcp.step(start + 30000, false, true, 1) == LinkStep::Again;
}

bool run(uint32_t start) {
  return nearRetry(start, false, false, false) && nearRetry(start, true, false, false)
         && nearRetry(start, false, true, false) && nearRetry(start, false, false, true)
         && controls(start);
}
}  // namespace

int main() {
  const bool ok = run(0) && run(0xfffffff0u);
  std::puts(ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}
