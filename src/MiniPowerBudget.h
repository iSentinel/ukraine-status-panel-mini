#pragma once
#include <stdint.h>
namespace uspmini {
// Time limits for one power schedule request. The schedule server's TLS
// handshake took more than 4 s on the device (weather takes about 6 s).
constexpr uint32_t kPowerHandshakeMs=8000;
constexpr uint32_t kPowerHttpMs=2000;
constexpr uint32_t kPowerReserveMs=0;
// A schedule request may push the next alert check back by up to this much.
// It happens at most twice per schedule refresh (summary and group requests,
// normally every 15 minutes).
constexpr uint32_t kPowerAlertSlackMs=3000;

/**
 * Check that a whole schedule request fits before the next check of
 * another feed (alerts or weather), allowing a small, bounded delay.
 *
 * @param now    current millis().
 * @param last   millis() of the other feed's last check.
 * @param delay  time until that feed's next check is due.
 * @return true when the request can start now.
 */
inline bool powerWindow(uint32_t now,uint32_t last,uint32_t delay) {
  const uint32_t elapsed=now-last;
  const uint32_t limit=delay+kPowerAlertSlackMs;
  return elapsed<limit && limit-elapsed>=kPowerHandshakeMs+kPowerHttpMs+kPowerReserveMs;
}
}
