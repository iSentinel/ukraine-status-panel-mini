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

// Closes waiting connections, the oldest first, until `needFree` bytes are
// free or none is left. A closed client may connect again.
//   server     the listening server: hasClient() says whether a connection
//              waits, accept() takes the oldest one.
//   freeHeap   returns the free memory now, in bytes.
// Returns the number of closed connections.
template <class Server, class FreeFn>
uint8_t closeWaiting(Server& server, uint32_t needFree, FreeFn freeHeap) {
  uint8_t closed = 0;
  while (freeHeap() < needFree && server.hasClient()) {
    auto client = server.accept();   // its memory is free when `client` ends
    client.abort();
    ++closed;
  }
  return closed;
}

}  // namespace waitingclients
