// Host-only stand-in for the network library (lwIP): the parts of a
// connection that src/ClosedConnectionsLwip.h uses. The states have the
// order of the real tcpbase.h.
#pragma once
#include <stdint.h>

enum tcp_state {
  CLOSED, LISTEN, SYN_SENT, SYN_RCVD, ESTABLISHED, FIN_WAIT_1, FIN_WAIT_2,
  CLOSE_WAIT, CLOSING, LAST_ACK, TIME_WAIT
};

struct tcp_pcb {
  tcp_pcb* next;
  void* callback_arg;   // the owner; null once the panel has closed it
  tcp_state state;
  uint32_t lastack;
};

extern tcp_pcb* tcp_active_pcbs;
void tcp_abort(tcp_pcb* connection);
