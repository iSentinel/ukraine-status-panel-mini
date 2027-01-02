// Host stand-in for the network library: only what ShortPackets.cpp uses.
#pragma once
#include <cstdint>

using u16_t = uint16_t;
struct ip_addr_t {
  uint32_t addr;
};
struct netif {
  uint8_t num;
};
