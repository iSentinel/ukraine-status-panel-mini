#pragma once
#include <lwip/priv/tcp_priv.h>   // the library's list of connections
#include "ClosedConnections.h"

// The rule of ClosedConnections.h on the real list of the network library
// (lwIP). The same code for the ESP8266 (Platform.cpp) and the ESP32 boards
// (Platform_esp32.cpp); only the place it is called from differs.
namespace closedconn {

/**
 * True when the panel has closed the connection and lwIP waits for the other
 * side.
 *
 * Both cores clear callback_arg when they let go of a connection
 * (ESP8266 core 3.1.2: ClientContext::close(); ESP-IDF: close() of a socket,
 * lwip_netconn_do_close_internal()), so one still in use is never taken.
 * lwIP itself ends the later states: FIN_WAIT_2 after 20 s, TIME_WAIT after
 * its own time or when a new connection needs the room.
 */
inline bool waitsForOtherSide(const tcp_pcb& c) {
  return !c.callback_arg &&
         (c.state == FIN_WAIT_1 || c.state == CLOSING || c.state == LAST_ACK);
}

/**
 * Drop the closed connections whose other side confirms nothing any more.
 *
 * Call it only where lwIP cannot change its list at the same time.
 *
 * @param now millis()
 */
inline void dropSilent(uint32_t now) {
  static Watch<tcp_pcb> watch;
  watch.run(tcp_active_pcbs, now, waitsForOtherSide, tcp_abort);
}

}  // namespace closedconn
