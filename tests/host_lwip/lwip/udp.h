// Host-only stand-in for the network library (lwIP): packets without a
// connection (UDP).
#pragma once
#include <stddef.h>
#include "netif.h"

struct pbuf {
  void* payload;
  uint16_t tot_len;
};
enum { PBUF_TRANSPORT, PBUF_RAM };
pbuf* pbuf_alloc(int layer, uint16_t size, int kind);
void pbuf_realloc(pbuf* packet, uint16_t size);
void pbuf_free(pbuf* packet);
inline uint8_t pbuf_get_at(const pbuf* packet, uint16_t at) {
  return static_cast<const uint8_t*>(packet->payload)[at];
}

struct udp_pcb;
using udp_recv_fn = void (*)(void* self, udp_pcb*, pbuf*, const ip_addr_t* from, uint16_t port);
struct udp_pcb {
  uint8_t ttl, groupTtl;
  uint16_t port;
  udp_recv_fn receive;
  void* self;
};
#define IP4_ADDR_ANY (static_cast<const ip_addr_t*>(nullptr))
udp_pcb* udp_new();
int8_t udp_bind(udp_pcb* socket, const ip_addr_t* address, uint16_t port);
void udp_recv(udp_pcb* socket, udp_recv_fn receive, void* self);
inline void udp_set_multicast_ttl(udp_pcb* socket, uint8_t ttl) { socket->groupTtl = ttl; }
int8_t udp_sendto_if(udp_pcb* socket, pbuf* packet, const ip_addr_t* to, uint16_t port, netif* link);
