// Host test for src/ShortPackets.cpp (issue 431): servers are asked for
// shorter pieces on the connection to the router, and nowhere else. The
// network library is played by a small stand-in.
#define ARDUINO_ARCH_ESP8266
#include "../src/ShortPackets.cpp"

#include <cassert>
#include <cstdio>

// The original: takes what it is given, or less where the link needs it.
static uint16_t g_linkLimit = 1460;
extern "C" u16_t __real_tcp_eff_send_mss_netif(u16_t usual, netif*, const ip_addr_t*) {
  return usual < g_linkLimit ? usual : g_linkLimit;
}

static uint16_t sizeFor(uint16_t usual, netif* link) {
  const ip_addr_t server = {1};
  return __wrap_tcp_eff_send_mss_netif(usual, link, &server);
}

static void testOnlyTheRouterLinkChanges() {
  netif router = {STATION_IF}, setupNetwork = {SOFTAP_IF};
  assert(sizeFor(536, &router) == uspmini::kPieceBytes);
  assert(sizeFor(536, &setupNetwork) == 536);
  assert(sizeFor(536, nullptr) == 536);   // no way to the server
}

static void testNeverLarger() {
  netif router = {STATION_IF};
  assert(sizeFor(200, &router) == 200);   // the other side wants less
  g_linkLimit = 300;
  assert(sizeFor(536, &router) == 300);
  g_linkLimit = 1460;
}

// At 1 Mbit/s one byte takes 8 us. The piece gets 40 bytes of addresses, then
// 52 bytes of Wi-Fi addresses, encryption and checksum, and 192 us to start.
static void testPassesBetweenPulses() {
  constexpr uint32_t kPulseEveryUs = 4375;
  constexpr uint32_t kAirUs = (uspmini::kPieceBytes + 40 + 52) * 8 + 192;
  static_assert(kAirUs < kPulseEveryUs, "has to fit between two pulses");
}

int main() {
  testOnlyTheRouterLinkChanges();
  testNeverLarger();
  testPassesBetweenPulses();
  std::puts("test_short_packets: ok");
  return 0;
}
