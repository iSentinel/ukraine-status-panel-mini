// The panel's name in the home network (src/MiniMdnsLwip.h): that the panel
// joins the group of the questions, tells about itself after every connection
// and sends its answers to the right place. The network is a stand-in
// (tests/host_lwip); only a real panel shows that it works in the air.
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>
uint32_t millis();
#include "MiniMdnsLwip.h"

namespace {

using Packet = std::vector<uint8_t>;

ip_addr_t address(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  ip_addr_t out;
  IP_ADDR4(&out, a, b, c, d);
  return out;
}

const uint32_t kGroup = address(224, 0, 0, 251).addr;
const ip_addr_t kPhone = address(192, 168, 1, 7);

struct Sent {
  Packet packet;
  uint32_t to;
  uint16_t port;
  netif* link;
};

uint32_t g_now = 5000;
netif g_home{};          // no address yet
netif g_setup{address(192, 168, 4, 1), address(255, 255, 255, 0), true};
netif* g_from = &g_home;
netif* g_joined = nullptr;
int g_joins = 0;
int g_joinsToFail = 0;    // the library has no memory for the group
int g_packets = 0;       // taken and not given back
bool g_noMemory = false;
udp_pcb g_socket{};
std::vector<Sent> g_sent;
std::function<void(netif*)> g_changed;

}  // namespace

uint32_t millis() { return g_now; }

// The library of the chip has its own record of the connection, which is no
// good for lwIP: here it never comes up.
extern "C" netif* eagle_lwip_getif(int) {
  static netif other{};
  return &other;
}

netif* netif_get_by_index(uint8_t index) {
  return index == 1 ? &g_home : index == 2 ? &g_setup : nullptr;
}
netif* ip_current_input_netif() { return g_from; }
bool LwipIntf::statusChangeCB(std::function<void(netif*)> call) {
  g_changed = std::move(call);
  return true;
}

int8_t igmp_joingroup_netif(netif* link, const ip4_addr_t* group) {
  assert(group->addr == kGroup);
  if (g_joinsToFail) {
    g_joinsToFail--;
    return -1;
  }
  g_joined = link;
  g_joins++;
  return ERR_OK;
}
int8_t igmp_leavegroup_netif(netif*, const ip4_addr_t* group) {
  assert(group->addr == kGroup);
  g_joined = nullptr;
  return ERR_OK;
}

pbuf* pbuf_alloc(int, uint16_t size, int) {
  if (g_noMemory) return nullptr;
  g_packets++;
  return new pbuf{calloc(1, size), size};
}
void pbuf_realloc(pbuf* packet, uint16_t size) {
  assert(size <= packet->tot_len);
  packet->tot_len = size;
}
void pbuf_free(pbuf* packet) {
  g_packets--;
  free(packet->payload);
  delete packet;
}

udp_pcb* udp_new() { return &g_socket; }
int8_t udp_bind(udp_pcb* socket, const ip_addr_t*, uint16_t port) {
  socket->port = port;
  return ERR_OK;
}
void udp_recv(udp_pcb* socket, udp_recv_fn receive, void* self) {
  socket->receive = receive;
  socket->self = self;
}
int8_t udp_sendto_if(udp_pcb* socket, pbuf* packet, const ip_addr_t* to, uint16_t port, netif* link) {
  assert(socket == &g_socket);
  const uint8_t* const data = static_cast<uint8_t*>(packet->payload);
  g_sent.push_back({Packet(data, data + packet->tot_len), to->addr, port, link});
  return ERR_OK;
}

namespace {

// "Which address has usp-test.local?"
Packet question() {
  const std::string text("\0\0\0\0\0\1\0\0\0\0\0\0\x08usp-test\x05local\0\0\1\0\1", 32);
  return Packet(text.begin(), text.end());
}

void ask(const ip_addr_t& from, uint16_t port, bool noMemory = false) {
  const Packet text = question();
  pbuf* const packet = pbuf_alloc(PBUF_TRANSPORT, uint16_t(text.size()), PBUF_RAM);
  std::copy(text.begin(), text.end(), static_cast<uint8_t*>(packet->payload));
  g_noMemory = noMemory;   // for the answer
  g_socket.receive(g_socket.self, &g_socket, packet, &from, port);
  g_noMemory = false;
}

// How many packets went to everybody in the home network since the last look
size_t toAll() {
  size_t count = 0;
  for (const Sent& sent : g_sent) {
    if (sent.to != kGroup) continue;
    assert(sent.port == 5353 && sent.link == &g_home);
    const std::string text(sent.packet.begin(), sent.packet.end());
    assert(text.find("usp-test") != std::string::npos);
    assert(text.find(std::string("\xC0\xA8\x01\x28", 4)) != std::string::npos);   // 192.168.1.40
    count++;
  }
  g_sent.clear();
  return count;
}

void runFor(minimdns::Responder& panel, uint32_t ms) {
  for (uint32_t i = 0; i < ms; i += 10, g_now += 10) panel.run(g_now);
}

void testNewsAfterConnection(minimdns::Responder& panel) {
  panel.begin("usp-test");
  assert(g_socket.port == 5353 && g_socket.ttl == 255 && g_socket.groupTtl == 255);
  runFor(panel, 5000);
  assert(!g_joined && g_sent.empty());   // not connected yet

  g_home = {address(192, 168, 1, 40), address(255, 255, 255, 0), true};
  runFor(panel, 5000);
  assert(g_joined == &g_home && g_joins == 1);
  assert(toAll() == 2);

  // A new access point does not know the panel
  g_joined = nullptr;
  g_changed(&g_home);
  runFor(panel, 5000);
  assert(g_joined == &g_home && g_joins == 2);
  assert(toAll() == 2);
}

// Joining fails for a while: the panel tries again by itself once a second
void testJoinAgain(minimdns::Responder& panel) {
  g_joinsToFail = 3;
  g_changed(&g_home);
  runFor(panel, 1500);
  assert(!g_joined && g_joinsToFail >= 1 && g_sent.empty());
  runFor(panel, 5000);
  assert(g_joined == &g_home && !g_joinsToFail);
  assert(toAll() == 2);
}

void testAnswers() {
  ask(kPhone, 5353);
  assert(toAll() == 1);
  ask(kPhone, 5353);   // everybody has heard it in this second
  assert(toAll() == 0);

  ask(kPhone, 40000);   // a program with a port of its own gets its own answer
  assert(g_sent.size() == 1);
  assert(g_sent[0].to == kPhone.addr && g_sent[0].port == 40000 && g_sent[0].link == &g_home);
  g_sent.clear();

  ask(address(10, 0, 0, 7), 40000);   // not from the home network
  assert(g_sent.empty());
}

void testNoMemory() {
  g_now += 2000;
  ask(kPhone, 5353, true);
  assert(g_sent.empty());
}

}  // namespace

int main() {
  minimdns::Responder panel;
  testNewsAfterConnection(panel);
  testJoinAgain(panel);
  testAnswers();
  testNoMemory();
  assert(g_packets == 0);   // every packet was given back
  puts("mini mdns on the network: ok");
  return 0;
}
