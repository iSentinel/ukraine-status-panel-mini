// Host model of the Ultra alert precheck after an oversized TLS record.
// The trigger is injected. There are no network calls, hardware or heap measurements.
#include <cstdio>
#include <initializer_list>
#include "TlsGate.h"
#include "MiniAlertSource.h"
#include "MiniPollPolicy.h"
#include "WaitingClients.h"

namespace {
using namespace uspmini;
using waitingclients::Room;

struct Queue {
  struct Client {
    void abort() {}
  };
  bool waiting = true;
  bool hasClient() const { return waiting; }
  Client accept() { waiting = false; return {}; }
};

Room required(uint16_t rx) {
  return {tlsFreeNeed(rx, tlsTrustHeap(true, true)), tlsBlockNeed(rx)};
}

// A single provider, no configuration change. At each retry one pending
// client costs 1,000 bytes. The block size is held constant for the model.
bool run(Room idle, unsigned expectedSkips, unsigned expectedClosed) {
  AlertRetry retry;
  uint16_t rx = nextRx(4096, true);
  uint32_t due = alertRetryDelay(-1, "TLS", retry);
  unsigned skipped = 0, closed = 0;
  while (due <= 120000) {
    Queue queue;
    auto room = [&]() -> Room {
      return {idle.free - (queue.waiting ? 1000u : 0u), idle.block};
    };
    closed += waitingclients::closeWaiting(queue, required(rx), 1, room);
    if (room().covers(required(rx))) break;
    ++skipped;
    rx = nextRx(rx, false);
    due += alertRetryDelay(0, "TLS heap before trust", retry);
  }
  std::printf("free=%u block=%u skipped=%u closed=%u next_ms=%u rx=%u\n",
              unsigned(idle.free), unsigned(idle.block), skipped, closed,
              unsigned(due), unsigned(rx));
  return skipped == expectedSkips && closed == expectedClosed && rx == 8192
         && idle.covers(required(4096));
}

bool regional(bool alternate) {
  AlertSource source;
  source.reset(alternate);
  uint16_t rx = nextRx(4096, true);
  for (unsigned i = 1; i <= 2; ++i) {
    AlertCheckEnd skip;
    skip.noMemory = true;
    const auto before = source.server();
    source.finish(skip, 3000 * i, 3000);
    if (before != source.server()) rx = 4096;
  }
  std::printf("regional alternate=%u rx=%u\n", unsigned(alternate), unsigned(rx));
  return rx == (alternate ? 4096 : 8192);
}
}  // namespace

int main() {
  for (uint16_t rx : {4096, 8192, 16384}) {
    const auto room = required(rx);
    std::printf("rx=%u needs=%u/%u\n", unsigned(rx), unsigned(room.free), unsigned(room.block));
  }
  const bool ok = run({30000, 20000}, 9, 9) && run({33000, 9000}, 9, 9)
                  && run({33000, 20000}, 0, 0) && run({31500, 20000}, 0, 1)
                  && regional(false) && regional(true);
  std::puts(ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}
