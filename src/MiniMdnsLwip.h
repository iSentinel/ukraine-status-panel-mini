#pragma once
#include <LwipIntf.h>
#include <lwip/igmp.h>
#include <lwip/ip.h>
#include <lwip/netif.h>
#include <lwip/udp.h>
#include "MiniMdns.h"

// The name of the panel in the home network (MiniMdns.h) on the network
// library of the ESP8266 (lwIP). Questions are answered at once, where lwIP
// hands them over; nothing is kept between them.
//
// lwIP works only while the main loop waits or yields, so nothing here runs
// at the same time as the loop.

namespace minimdns {

/** The bytes of a received packet; -1 behind its end. */
struct PacketBytes {
  const pbuf* packet;
  int operator()(size_t at) const {
    return at < packet->tot_len ? pbuf_get_at(packet, uint16_t(at)) : -1;
  }
};

class Responder {
 public:
  /** Starts to answer for `host`, which must stay in memory. */
  void begin(const char* host) {
    host_ = host;
    news_ = kNewsTimes;
    if (socket_) return;
    socket_ = udp_new();
    if (!socket_) return;
    udp_bind(socket_, IP4_ADDR_ANY, kPort);
    socket_->ttl = 255;
    udp_set_multicast_ttl(socket_, 255);
    udp_recv(socket_, onPacket, this);
    // A new connection or address: everybody must hear it
    LwipIntf::statusChangeCB([this](netif*) { news_ = kNewsTimes; });
  }

  /** Tells the network about the panel after a new connection. Call in the loop. */
  void run(uint32_t now) {
    if (!news_ || !socket_ || now - newsAt_ < 1000) return;
    // Not eagle_lwip_getif(): that one gives the chip library's own record of
    // the connection, which has another layout. lwIP counts from 1.
    netif* const home = netif_get_by_index(STATION_IF + 1);
    if (!home || !netif_is_up(home) || ip4_addr_isany(netif_ip4_addr(home))) return;
    newsAt_ = now;
    // Without the group no question arrives: try again in a second
    if (news_ == kNewsTimes && !joinGroup(home)) return;
    sendAll(home, kAllNews);
    news_--;
  }

 private:
  // The news is told twice: the first packet may be lost.
  static constexpr uint8_t kNewsTimes = 2;

  static ip_addr_t group() {
    ip_addr_t address;
    IP_ADDR4(&address, 224, 0, 0, 251);
    return address;
  }

  // Again after every connection: a new access point does not know that the
  // panel wants the questions. False when it did not work.
  static bool joinGroup(netif* home) {
    const ip_addr_t address = group();
    igmp_leavegroup_netif(home, ip_2_ip4(&address));
    return igmp_joingroup_netif(home, ip_2_ip4(&address)) == ERR_OK;
  }

  static void onPacket(void* self, udp_pcb*, pbuf* packet, const ip_addr_t* from, uint16_t port) {
    static_cast<Responder*>(self)->answer(PacketBytes{packet}, *from, port);
    pbuf_free(packet);
  }

  void answer(const PacketBytes& in, const ip_addr_t& from, uint16_t port) {
    netif* const home = ip_current_input_netif();
    // Only the home network gets an answer
    if (!home || !ip4_addr_netcmp(ip_2_ip4(&from), netif_ip4_addr(home), netif_ip4_netmask(home))) return;
    const Query query = readQuery(in, host_, port != kPort);
    if (!query.records) return;
    if (!query.direct) return sendAll(home, query.records);
    send(home, from, port, [&](Reply& reply) {
      return port == kPort ? reply.forAll(query.records) : reply.forOwnPort(query, in);
    });
  }

  void sendAll(netif* home, uint8_t records) {
    if (!pace_.take(records, millis())) return;
    send(home, group(), kPort, [records](Reply& reply) { return reply.forAll(records); });
  }

  // Without free memory nothing is sent: the other side asks again.
  template <class Write>
  void send(netif* home, const ip_addr_t& to, uint16_t port, Write write) {
    pbuf* const packet = pbuf_alloc(PBUF_TRANSPORT, kReplySize, PBUF_RAM);
    if (!packet) return;
    Reply reply(static_cast<uint8_t*>(packet->payload), host_,
                reinterpret_cast<const uint8_t*>(netif_ip4_addr(home)));
    pbuf_realloc(packet, uint16_t(write(reply)));
    udp_sendto_if(socket_, packet, &to, port, home);
    pbuf_free(packet);
  }

  const char* host_ = "";
  udp_pcb* socket_ = nullptr;
  uint32_t newsAt_ = 0;
  Pace pace_;
  uint8_t news_ = 0;
};

}  // namespace minimdns
