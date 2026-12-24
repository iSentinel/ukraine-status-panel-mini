#pragma once
#include <stdint.h>
namespace uspmini {
// Time limits for one power schedule request. The schedule server's TLS
// handshake took more than 4 s on the device (weather takes about 6 s).
constexpr uint32_t kPowerHandshakeMs=8000;
constexpr uint32_t kPowerHttpMs=2000;
constexpr uint32_t kPowerReserveMs=0;
// The backup source (MiniPowerBackup.h) sends up to 40 KB at once, so it gets more
// time for the answer and less for the handshake. Together they are not
// longer than a request to the main source: powerWindow() covers both.
constexpr uint32_t kBackupHandshakeMs=6000;
constexpr uint32_t kBackupHttpMs=4000;
static_assert(kBackupHandshakeMs+kBackupHttpMs<=kPowerHandshakeMs+kPowerHttpMs,
              "a backup request must fit the time kept free for a schedule request");
// A schedule request may push the next alert check back by up to this much.
// It happens at most twice per schedule refresh (summary and group requests,
// normally every 15 minutes).
constexpr uint32_t kPowerAlertSlackMs=3000;

// ESP8266 core 3.1.2 opens TCP through the secure client's owned
// WiFiClient. Its timeout is independent of the wrapper and TLS engine.
// Return false before subtraction if setup already consumed the budget.
template <class Transport>
inline bool prepareTcp(Transport* transport, uint32_t now, uint32_t start,
                       uint32_t budget) {
  const uint32_t elapsed = now - start;
  if (elapsed >= budget) return false;
  if (budget == kPowerHandshakeMs && transport)
    transport->setTimeout(budget - elapsed);
  return true;
}

// ESP8266 core 3.1.2 resets the owned TLS context to 5000 ms after
// connecting. Both availableForWrite() and write() can wait in BearSSL.
// Also used just before the TLS handshake, where the core sets 15000 ms.
// Never extend a shorter core timeout or pass zero as a fresh timeout.
template <class Transport>
inline bool prepareHttpWrite(Transport* transport, uint32_t now, uint32_t start,
                             uint32_t budget) {
  const uint32_t elapsed = now - start;
  if (elapsed >= budget) return false;
  const uint32_t left = budget - elapsed;
  if (transport && transport->getTimeout() > left)
    transport->setTimeout(left);
  return true;
}

/**
 * Look up the address of a server within the time limit of a request.
 *
 * @param transport  the TCP client; its time limit becomes what is left.
 * @param start      millis() when the request started.
 * @param budget     time limit for address, connection and handshake.
 * @param now        returns the current millis().
 * @param lookup     looks the address up, waiting at most the given time.
 * @return true when the address is known and there is time left.
 */
template <class Transport, class Clock, class Lookup>
inline bool lookupInTime(Transport* transport, uint32_t start, uint32_t budget,
                         Clock now, Lookup lookup) {
  const uint32_t elapsed = now() - start;
  if (elapsed >= budget || !lookup(budget - elapsed)) return false;
  return prepareHttpWrite(transport, now(), start, budget);
}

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
