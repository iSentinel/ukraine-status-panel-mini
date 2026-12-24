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

  // The address of the server, for a request with 3 s to connect. `clock` is
  // the time, `takes` how long the lookup needs, `asked` how long it may wait.
  uint32_t clock = 0, takes = 0, asked = 0;
  bool known = true;
  const auto now = [&]() { return clock; };
  const auto lookup = [&](uint32_t wait) {
    asked = wait;
    clock += takes < wait ? takes : wait;
    return known && takes < wait;
  };
  const auto find = [&](uint32_t start, uint32_t at, uint32_t time) {
    clock = at;
    takes = time;
    asked = 0;
    tcp.timeout = 15000;
    return lookupInTime(&tcp, start, 3000, now, lookup);
  };
  assert(find(10, 20, 0) && asked == 2990 && tcp.timeout == 2990);   // known already
  assert(find(10, 20, 900) && asked == 2990 && tcp.timeout == 2090);
  assert(find(UINT32_MAX - 4, 15, 900) && tcp.timeout == 2080);      // millis() starts again
  assert(!find(10, 20, 9000) && clock == 3010);   // no answer: ends with the limit
  assert(!find(10, 3010, 0) && asked == 0);       // no time left: not even asked
  known = false;                                  // "no such name" comes at once
  assert(!find(10, 20, 30) && clock == 50);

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
