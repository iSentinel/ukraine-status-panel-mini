// ShortPackets.cpp - see ShortPackets.h. The ESP32 builds compile this file
// to nothing.
#if defined(ARDUINO_ARCH_ESP8266)
#include "ShortPackets.h"
#include <lwip/netif.h>
#include <user_interface.h>

// --wrap in platformio.ini sends the calls of the network library here;
// __real_tcp_eff_send_mss_netif() is the original. Connections over the setup
// network of the panel keep the usual size.
extern "C" u16_t __real_tcp_eff_send_mss_netif(u16_t usual, netif* link, const ip_addr_t* to);
extern "C" u16_t __wrap_tcp_eff_send_mss_netif(u16_t usual, netif* link, const ip_addr_t* to) {
  const u16_t size = __real_tcp_eff_send_mss_netif(usual, link, to);
  return link && link->num == STATION_IF ? uspmini::shortPiece(size) : size;
}
#endif
