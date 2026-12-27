// WaitingClients.h - closes connections to the web page that wait for their
// turn, when an alert check needs their memory (ESP8266, issue #307).
//
// Why: the web page answers one connection at a time. The others wait, and
// each of them keeps the bytes it has already sent in memory (up to about
// 2.5 KB). Four connections with unfinished requests left an Ultra 21 to
// 23 KB of free memory, and no alert check could start.
//
// How: the number of waiting connections is limited in platformio.ini
// (MAX_PENDING_CLIENTS_PER_PORT). When an alert check still did not start
// for lack of memory, closeWaiting() makes room before the next try.
//
// No Arduino types, so that tests/test_waiting_clients.cpp builds it on a
// computer.
#pragma once
#include <stdint.h>

namespace waitingclients {

// Free memory: how much there is, or how much is needed.
struct Room {
  uint32_t free = 0;    // in all, bytes
  uint32_t block = 0;   // in one piece, bytes
  constexpr Room() = default;
  constexpr Room(uint32_t inAll, uint32_t inOnePiece) : free(inAll), block(inOnePiece) {}
  constexpr bool covers(const Room& need) const {
    return free >= need.free && block >= need.block;
  }
};

// Closes waiting connections, the oldest first, until there is room for
// `need`, none is left or `most` are closed. A new client can take the place
// of a closed one at once, so only `most` ends this for sure: an alert check
// waits for it. A closed client may connect again.
//   server    the listening server: hasClient() says whether a connection
//             waits, accept() takes the oldest one.
//   roomNow   returns the free memory now (Room).
// Returns the number of closed connections.
template <class Server, class RoomFn>
uint8_t closeWaiting(Server& server, const Room& need, uint8_t most, RoomFn roomNow) {
  uint8_t closed = 0;
  while (closed < most && server.hasClient() && !roomNow().covers(need)) {
    auto client = server.accept();   // its memory is free when `client` ends
    client.abort();
    ++closed;
  }
  return closed;
}

}  // namespace waitingclients
