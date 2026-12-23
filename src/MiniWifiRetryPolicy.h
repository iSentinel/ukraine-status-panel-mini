#pragma once
#include <stdint.h>

namespace uspmini {
// Pure policy: no SDK calls, allocations or flash writes.
struct WifiRetryPolicy {
  static constexpr uint32_t kInitialBackoff = 15000;
  static constexpr uint32_t kMaxBackoff = 30000;
  static constexpr uint32_t kDhcpGrace = 30000;
  uint32_t deadline = 0;
  uint32_t backoff = kInitialBackoff;
  bool graceUsed = false;

  bool expired(uint32_t now) const {
    return static_cast<int32_t>(now - deadline) >= 0;
  }
  void start(uint32_t now, uint32_t budget) {
    deadline = now + budget;
    graceUsed = false;
  }
  bool extendDhcp(uint32_t now, bool associated) {
    if (!expired(now) || !associated || graceUsed) return false;
    graceUsed = true;
    deadline = now + kDhcpGrace;
    return true;
  }
  void retryLater(uint32_t now) {
    deadline = now + backoff;
    backoff = kMaxBackoff;
  }
  void connected() { backoff = kInitialBackoff; }
};
}  // namespace uspmini
