// Host test for src/TimeWaitGuard.cpp (issue 333): the network library frees
// the oldest closed connection, but never the one it is working on.
// The library's own function is played by a stand-in, written after its
// machine code. This test says nothing about the real library: that takes a
// panel.
#define ARDUINO_ARCH_ESP8266
#include "../src/TimeWaitGuard.cpp"

#include <cassert>
#include <cstdio>
#include <initializer_list>

tcp_pcb* tcp_tw_pcbs = nullptr;
uint32_t tcp_ticks = 0;

namespace {
constexpr int kKept = 5;   // MEMP_NUM_TCP_PCB_TIME_WAIT of the core
tcp_pcb* g_freed = nullptr;

// Puts the closed connection first in the list, as the library does, and
// frees older ones while there are too many. True: `now` is still there.
bool closeLate(tcp_pcb& now, void (*killOldest)()) {
  now.next = tcp_tw_pcbs;
  tcp_tw_pcbs = &now;
  for (;;) {
    int count = 0;
    for (tcp_pcb* at = tcp_tw_pcbs; at; at = at->next) ++count;
    if (count <= kKept) break;
    killOldest();
  }
  for (tcp_pcb* at = tcp_tw_pcbs; at; at = at->next)
    if (at == &now) return true;
  return false;
}

// Five closed connections, the last packet of each one tick apart, and one
// more that the other side closed `lateTicks` after the panel did.
bool lateOneStays(uint32_t start, uint32_t lateTicks, void (*killOldest)()) {
  tcp_tw_pcbs = g_freed = nullptr;
  static tcp_pcb closed[kKept];
  for (int i = 0; i < kKept; ++i) {
    closed[i] = tcp_pcb{};
    closed[i].tmr = start + uint32_t(i);
    closed[i].next = tcp_tw_pcbs;
    tcp_tw_pcbs = &closed[i];
  }
  tcp_ticks = start + kKept;
  static tcp_pcb late;
  late = tcp_pcb{};
  late.tmr = tcp_ticks - lateTicks;
  const bool stays = closeLate(late, killOldest);
  assert(g_freed == (stays ? &closed[0] : &late));   // only the oldest one goes
  return stays;
}
}  // namespace

// tcp_kill_timewait() of the library: frees the one with the oldest time.
extern "C" void __real_tcp_kill_timewait(void) {
  tcp_pcb* oldest = nullptr;
  uint32_t age = 0;
  for (tcp_pcb* at = tcp_tw_pcbs; at; at = at->next)
    if (tcp_ticks - at->tmr >= age) {
      age = tcp_ticks - at->tmr;
      oldest = at;
    }
  if (!oldest) return;
  tcp_pcb** link = &tcp_tw_pcbs;
  while (*link != oldest) link = &(*link)->next;
  *link = oldest->next;
  g_freed = oldest;
}

int main() {
  for (uint32_t start : {100u, UINT32_MAX - 2}) {   // also when the clock starts again from 0
    // Closed at once: no difference. Closed late: only the guard keeps it.
    assert(lateOneStays(start, 0, __real_tcp_kill_timewait));
    assert(!lateOneStays(start, 12, __real_tcp_kill_timewait));
    for (uint32_t late : {0u, 5u, 12u, 60u})
      assert(lateOneStays(start, late, __wrap_tcp_kill_timewait));
  }
  tcp_tw_pcbs = g_freed = nullptr;
  __wrap_tcp_kill_timewait();   // nothing is closed: nothing happens
  assert(!g_freed);
  std::puts("time wait guard: ok");
}
