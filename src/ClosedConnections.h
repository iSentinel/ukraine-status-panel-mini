#pragma once
#include <stdint.h>

// When to drop a connection that the panel has already closed.
//
// After stop() the network library of the ESP8266 (lwIP) keeps a closed
// connection until the other side confirms the end. When the other side is
// gone (a phone left the Wi-Fi, a server went down), lwIP repeats the last
// packets for 19 to 32 minutes and holds up to about 1 KB of memory all that
// time. An alert check needs that memory.
//
// Only rules, no network calls: tested on a computer
// (tests/test_closed_connections.cpp). Platform.cpp runs them.
namespace closedconn {

// How long the other side may stay silent before its closed connection is
// dropped. Lost packets are repeated several times before that.
constexpr uint32_t kSilentMs = 10000;

/**
 * Drop the closed connections whose other side has been silent too long.
 *
 * @param first   first connection of the library's list
 * @param now     the library's clock, in ticks
 * @param limit   longest silence, in ticks
 * @param closing closing(connection): true when the panel has closed it and
 *                the library still waits for the other side
 * @param drop    drop(connection): removes it from the list and frees it
 */
template <class Connection, class Closing, class Drop>
void dropSilent(Connection* first, uint32_t now, uint32_t limit, Closing closing, Drop drop) {
  while (first) {
    Connection* const next = first->next;   // drop() frees `first`
    // `tmr` is the time of the last packet from the other side.
    if (closing(*first) && uint32_t(now - first->tmr) >= limit) drop(first);
    first = next;
  }
}

}  // namespace closedconn
