#include <cassert>
#include "MiniPowerBudget.h"

struct Transport {
  uint32_t timeout = 15000;
  uint32_t getTimeout() const { return timeout; }
  void setTimeout(uint32_t ms) { timeout = ms; }
};

int main() {
  using namespace uspmini;
  Transport tcp;
  assert(prepareTcp(&tcp, 12, 10, 10000));
  assert(tcp.timeout == 15000);  // Normal requests keep core defaults.
  assert(prepareTcp(&tcp, 10, 10, kPowerHandshakeMs));
  assert(tcp.timeout == 8000);
  assert(prepareTcp(&tcp, 15, UINT32_MAX - 4, kPowerHandshakeMs));
  assert(tcp.timeout == 7980);
  assert(prepareTcp(&tcp, 8009, 10, kPowerHandshakeMs));
  assert(tcp.timeout == 1);
  assert(!prepareTcp(&tcp, 8010, 10, kPowerHandshakeMs));
  assert(!prepareTcp(&tcp, 8011, 10, kPowerHandshakeMs));
  assert(!prepareTcp(&tcp, 10010, 10, 10000));
  assert(tcp.timeout == 1);

  // The alert map and the target list: 3 seconds to connect in all.
  tcp.timeout = 5000;
  assert(prepareTcp(&tcp, 510, 10, 3000));
  assert(tcp.timeout == 2500);
  assert(!prepareTcp(&tcp, 3010, 10, 3000));

  tcp.timeout = 5000;  // Core reset after a successful handshake.
  assert(prepareHttpWrite(&tcp, 10, 10, 6000));
  assert(tcp.timeout == 5000);
  assert(prepareHttpWrite(&tcp, 10, 10, kPowerHttpMs));
  assert(tcp.timeout == 2000);
  assert(prepareHttpWrite(&tcp, 15, UINT32_MAX - 4, kPowerHttpMs));
  assert(tcp.timeout == 1980);
  assert(prepareHttpWrite(&tcp, 2009, 10, kPowerHttpMs));
  assert(tcp.timeout == 1);
  assert(!prepareHttpWrite(&tcp, 2010, 10, kPowerHttpMs));
  assert(!prepareHttpWrite(&tcp, 2011, 10, kPowerHttpMs));
  assert(tcp.timeout == 1);

  // Before the TLS handshake the core sets 15 s. The wait gets only what
  // name lookup and TCP left of the limit, and does not start without it.
  tcp.timeout = 15000;
  assert(prepareHttpWrite(&tcp, 1510, 10, kPowerHandshakeMs));
  assert(tcp.timeout == 6500);
  tcp.timeout = 15000;
  assert(prepareHttpWrite(&tcp, 1510, 10, 10000));   // an alert check
  assert(tcp.timeout == 8500);
  assert(!prepareHttpWrite(&tcp, 8010, 10, kPowerHandshakeMs));
}
