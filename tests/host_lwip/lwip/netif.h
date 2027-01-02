// Host-only stand-in for the network library (lwIP): the connections of the
// panel and the addresses, as far as src/MiniMdnsLwip.h uses them.
#pragma once
#include <stdint.h>

struct ip4_addr_t {
  uint32_t addr;   // the first number of the address is the first byte
};
using ip_addr_t = ip4_addr_t;

struct netif {
  ip4_addr_t address, mask;
  bool up;
};

constexpr int STATION_IF = 0;   // the number of the home network on the chip
constexpr int8_t ERR_OK = 0;

netif* netif_get_by_index(uint8_t index);   // counts from 1

inline bool netif_is_up(const netif* link) { return link->up; }
inline const ip4_addr_t* netif_ip4_addr(const netif* link) { return &link->address; }
inline const ip4_addr_t* netif_ip4_netmask(const netif* link) { return &link->mask; }
inline bool ip4_addr_isany(const ip4_addr_t* a) { return !a->addr; }
inline bool ip4_addr_netcmp(const ip4_addr_t* a, const ip4_addr_t* b, const ip4_addr_t* mask) {
  return !((a->addr ^ b->addr) & mask->addr);
}
inline const ip4_addr_t* ip_2_ip4(const ip_addr_t* a) { return a; }
inline void IP_ADDR4(ip_addr_t* out, uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  out->addr = a | uint32_t(b) << 8 | uint32_t(c) << 16 | uint32_t(d) << 24;
}
