#include <cassert>
#include "MiniPowerBudget.h"

struct Transport {
  uint32_t timeout = 15000;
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
}
