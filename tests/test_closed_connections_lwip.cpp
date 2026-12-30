// Which connections of the network library count as closed by the panel
// (src/ClosedConnectionsLwip.h). The time rule itself is tested in
// test_closed_connections.cpp.
#include <cassert>
#include <cstdio>
#include "ClosedConnectionsLwip.h"

tcp_pcb* tcp_active_pcbs = nullptr;

// Takes the connection out of the list, as the real one does.
void tcp_abort(tcp_pcb* connection) {
  tcp_pcb** link = &tcp_active_pcbs;
  while (*link != connection) link = &(*link)->next;
  *link = connection->next;
}

namespace {

// Looks at one connection twice, more than the waiting time apart. True
// when it was dropped.
bool dropped(tcp_state state, void* owner) {
  static uint32_t now = 0;
  tcp_pcb one = {nullptr, owner, state, 0};
  tcp_active_pcbs = &one;
  closedconn::dropSilent(now);
  assert(tcp_active_pcbs == &one);   // never at the first look
  now += closedconn::kWaitMs;
  closedconn::dropSilent(now);
  const bool gone = !tcp_active_pcbs;
  tcp_active_pcbs = nullptr;
  closedconn::dropSilent(++now);     // forget it before the next one
  return gone;
}

}  // namespace

int main() {
  int owner = 0;
  for (int number = CLOSED; number <= TIME_WAIT; ++number) {
    const tcp_state state = tcp_state(number);
    const bool waits = state == FIN_WAIT_1 || state == CLOSING || state == LAST_ACK;
    assert(dropped(state, nullptr) == waits);
    assert(!dropped(state, &owner));   // still in use: never taken
  }
  std::puts("closed connections of the network library: all checks passed");
  return 0;
}
