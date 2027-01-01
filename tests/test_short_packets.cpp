// Host test for src/ShortPackets.h (issue 431): servers are asked for shorter
// packets on the connection to the router, and nowhere else.
#include <cassert>
#include <cstdio>

#include "../src/ShortPackets.h"

namespace {

// The fields of the network library that the code uses.
struct Link {
  Link* next;
  uint8_t num;
  uint16_t mtu;
};
constexpr int kStation = 0;

void testOnlyTheRouterLinkChanges() {
  Link loopback{nullptr, 2, 1500};
  Link router{&loopback, kStation, 1500};
  Link setupNetwork{&router, 1, 1500};
  uspmini::askForShortPackets(&setupNetwork, kStation);
  assert(router.mtu == uspmini::kPacketBytes);
  assert(setupNetwork.mtu == 1500 && loopback.mtu == 1500);
}

void testNoLinks() {
  Link* none = nullptr;
  uspmini::askForShortPackets(none, kStation);
}

// At 1 Mbit/s one byte takes 8 us. 36 bytes of Wi-Fi addresses, encryption
// and checksum and 192 us of preamble come on top, rounded up here.
void testPassesBetweenPulses() {
  constexpr uint32_t kPulseEveryUs = 4375;
  constexpr uint32_t kAirUs = (uspmini::kPacketBytes + 52) * 8 + 192;
  static_assert(kAirUs < kPulseEveryUs, "has to fit between two pulses");
}

}  // namespace

int main() {
  testOnlyTheRouterLinkChanges();
  testNoLinks();
  testPassesBetweenPulses();
  std::puts("test_short_packets: ok");
  return 0;
}
