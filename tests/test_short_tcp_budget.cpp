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
}
