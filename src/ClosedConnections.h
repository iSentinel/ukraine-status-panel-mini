#pragma once
#include <stdint.h>

// When to drop a connection that the panel has already closed.
//
// After stop() the network library (lwIP) keeps a closed connection until
// the other side confirms the end. When the other side is gone (a phone left
// the Wi-Fi, a server went down), lwIP repeats the last packets for 20 to
// 40 minutes and holds their memory all that time: up to about 1 KB on the
// ESP8266, up to about 6 KB on the ESP32 boards, whose send buffer is
// larger. An alert check needs that memory.
//
// Only rules, no network calls: tested on a computer
// (tests/test_closed_connections.cpp). ClosedConnectionsLwip.h runs them.
namespace closedconn {

// How long a closed connection may stay without progress. Lost packets are
// repeated several times before that.
constexpr uint32_t kWaitMs = 10000;

/**
 * Finds the closed connections whose other side confirms nothing any more.
 *
 * The time is counted from the first look at the closed connection and
 * starts again each time the other side confirms more data (`lastack`).
 * lwIP's own time stamp (`tmr`) cannot be used: lwIP stops renewing it when
 * the panel closes the connection.
 */
template <class Connection>
class Watch {
 public:
  // Connections watched at a time. More than that wait for a free place, so
  // kWaitMs is not an upper limit from the close.
  static constexpr uint8_t kPlaces = 4;

  /**
   * Look at all connections and drop those without progress for kWaitMs.
   *
   * @param first   first connection of the library's list
   * @param now     millis()
   * @param closing closing(connection): true when the panel has closed it
   *                and the library still waits for the other side
   * @param drop    drop(connection): removes it from the list and frees it
   */
  template <class Closing, class Drop>
  void run(Connection* first, uint32_t now, Closing closing, Drop drop) {
    forgetGone(first, closing);
    while (first) {
      Connection* const next = first->next;   // drop() frees `first`
      if (closing(*first) && waitedTooLong(*first, now)) drop(first);
      first = next;
    }
  }

 private:
  struct Place {
    const Connection* connection;   // null: a free place
    uint32_t confirmed;             // its `lastack` when `since` was set
    uint32_t since;                 // millis() of the last progress
  };

  // Frees the places of connections that are no longer in the list.
  template <class Closing>
  void forgetGone(const Connection* first, Closing closing) {
    for (Place& place : places_) {
      const Connection* c = first;
      while (c && !(c == place.connection && closing(*c))) c = c->next;
      if (!c) place.connection = nullptr;
    }
  }

  // True once the connection has had no progress for kWaitMs. A new
  // connection at the address of a freed one is told apart by its
  // `lastack`; then its time starts from the beginning.
  bool waitedTooLong(const Connection& c, uint32_t now) {
    Place* const place = placeOf(c);
    if (!place) return false;
    if (place->connection != &c || place->confirmed != c.lastack) {
      *place = Place{&c, c.lastack, now};
      return false;
    }
    if (uint32_t(now - place->since) < kWaitMs) return false;
    place->connection = nullptr;
    return true;
  }

  // The place of this connection, else a free one, else null.
  Place* placeOf(const Connection& c) {
    Place* free = nullptr;
    for (Place& place : places_) {
      if (place.connection == &c) return &place;
      if (!place.connection) free = &place;
    }
    return free;
  }

  Place places_[kPlaces] = {};
};

}  // namespace closedconn
