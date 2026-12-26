// Host test for src/KeepAliveGuard.cpp (issue 333): the Wi-Fi library asks
// for a buffer for a keep-alive message while none is free.
// The functions of the closed library are played by small stand-ins here,
// written after its machine code. This test says nothing about the real
// library: that takes a panel. tools/run_host_tests.py builds it with -O2,
// because the guard depends on where it is called from, and the compiler
// may only move calls around when it optimises.
#define ARDUINO_ARCH_ESP8266
#define NONOSDK22x_190703
#include "../src/KeepAliveGuard.cpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace {

constexpr int kBuffers = 8;   // the library has 8 small buffers
Frame g_pool[kBuffers];
int g_used = 0;               // buffers in use
int g_sent = 0;               // messages that reached the real send function
bool g_stopped = false;       // the library would have stopped in its loop
uint8_t g_body;               // stands for the body of a real message

uint32_t g_now = 0;           // the clock of the panel

}  // namespace

extern "C" unsigned long millis() { return g_now; }

extern "C" Frame* __real_ieee80211_getmgtframe(uint8_t** body, int, int) {
  if (g_used == kBuffers) return nullptr;
  *body = &g_body;
  return &g_pool[g_used++];
}

extern "C" int __real_ppTxPkt(Frame*) {
  g_sent++;
  return 7;   // any value: the guard must pass it on
}

// The callers are far apart in memory, as in the library, so that the guard
// can tell them from each other. noipa: the compiler makes no copies of them
// at other addresses.
#define LIBRARY_CODE extern "C" __attribute__((noipa, aligned(4096)))

// The keep-alive message of the library: stops when it gets no buffer, and
// writes the header, the lengths and the flags otherwise.
LIBRARY_CODE void pm_send_nullfunc(int, int) {
  uint8_t* body = nullptr;
  Frame* frame = __wrap_ieee80211_getmgtframe(&body, 24, 0);
  if (!frame) {
    g_stopped = true;
    return;
  }
  if (frame == &g_spare) {
    assert(body == frame->data + 24 && frame->first->data == frame->data);
    std::memset(frame->data, 0xAA, 24);
    std::memset(frame->flags, 0xAA, 32);
    frame->headerBytes = 24;
  }
  __wrap_ppTxPkt(frame);
}

// Another function of the library with the same request. It handles "no
// buffer" itself.
LIBRARY_CODE Frame* otherSender(int header, int payload) {
  uint8_t* body = nullptr;
  Frame* frame = __wrap_ieee80211_getmgtframe(&body, header, payload);
  asm volatile("");   // keeps this a real call with its own return address
  return frame;
}

// When the silence of the router counts as a dead connection.
static void testDeadConnection() {
  for (uint32_t start : {0u, UINT32_MAX - 25000u}) {   // also when the clock starts again at 0
    keepalive::SkipRun run;
    assert(!run.dead(start));
    run.note(start);
    run.note(start + 10000);
    assert(!run.dead(start + 10000));          // two in a row are not enough
    run.note(start + 20000);
    assert(run.dead(start + 20000) && run.dead(start + 30000));
    assert(!run.dead(start + 40000));          // none followed: the router is back
    run.note(start + 60000);                   // a new silence counts from one
    run.note(start + 70000);
    assert(!run.dead(start + 70000));
  }
}

int main() {
  testDeadConnection();

  // Buffers are free: the library's own message is sent.
  pm_send_nullfunc(0, 0);
  assert(g_used == 1 && g_sent == 1 && keepalive::skipped() == 0);

  // No buffer is free: the message is left out, however often.
  g_used = kBuffers;
  for (int i = 0; i < 1000; i++) {
    assert(keepalive::connectionDead() == (i >= 3));
    pm_send_nullfunc(0, 0);
    g_now += 10000;
  }
  assert(!g_stopped && g_sent == 1 && keepalive::skipped() == 1000);

  // The connection ends and is back 2 seconds later: the old silence must not
  // restart the panel. Three new ones in a row still do. The total stays.
  assert(keepalive::connectionDead());
  keepalive::connectionLost();
  g_now += 2000;
  assert(!keepalive::connectionDead());
  for (int i = 0; i < 3; i++) {
    assert(!keepalive::connectionDead());
    pm_send_nullfunc(0, 0);
    g_now += 10000;
  }
  assert(keepalive::connectionDead() && keepalive::skipped() == 1003);

  // Every other function still learns that there is no buffer.
  assert(otherSender(24, 0) == nullptr);
  assert(otherSender(24, 40) == nullptr);

  // Buffers are free again: messages go out as before, with the answer of
  // the send function.
  g_used = 0;
  pm_send_nullfunc(0, 0);
  assert(g_sent == 2 && keepalive::skipped() == 1003);
  assert(__wrap_ppTxPkt(otherSender(24, 0)) == 7 && g_sent == 3);

  std::puts("PASS keep-alive guard");
}
