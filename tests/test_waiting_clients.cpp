// Host test of src/WaitingClients.h: connections that wait for the web page
// give their memory back to an alert check (issue #307).
// Run: g++ -std=c++17 -Isrc tests/test_waiting_clients.cpp -o t && ./t
#include <cassert>
#include <cstdio>
#include <deque>

#include "WaitingClients.h"

namespace {

uint32_t freeBytes = 0;   // the free memory of the stand-in panel

// A connection that keeps `held` bytes until it goes out of use.
class Client {
 public:
  Client(uint32_t held, int& aborted) : held_(held), aborted_(aborted) {}
  Client(const Client&) = delete;
  Client& operator=(const Client&) = delete;
  ~Client() { freeBytes += held_; }
  void abort() { ++aborted_; }

 private:
  uint32_t held_;
  int& aborted_;
};

struct Server {
  std::deque<uint32_t> waiting;   // bytes held by each waiting connection
  int aborted = 0;
  bool hasClient() const { return !waiting.empty(); }
  Client accept() {
    const uint32_t held = waiting.front();
    waiting.pop_front();
    return Client(held, aborted);
  }
};

int close(Server& server, uint32_t need) {
  return waitingclients::closeWaiting(server, need, [] { return freeBytes; });
}

// Enough memory: a browser that waits for its answer is left alone.
void testEnoughMemory() {
  Server server{{2500, 2500}};
  freeBytes = 28000;
  assert(close(server, 28000) == 0);
  assert(close(server, 0) == 0);   // 0: no memory is asked for
  assert(server.waiting.size() == 2 && server.aborted == 0);
}

// Only as many as needed, the oldest first.
void testStopsWhenThereIsRoom() {
  Server server{{2500, 1000, 700}};
  freeBytes = 25000;
  assert(close(server, 28000) == 2);
  assert(freeBytes == 28500);
  assert(server.waiting.size() == 1 && server.waiting.front() == 700);
  assert(server.aborted == 2);
}

// None left and still short: it ends, the check is refused as before.
void testNoneLeft() {
  Server server{{100, 100}};
  freeBytes = 20000;
  assert(close(server, 28000) == 2);
  assert(close(server, 28000) == 0);
  assert(server.waiting.empty());
}

}  // namespace

int main() {
  testEnoughMemory();
  testStopsWhenThereIsRoom();
  testNoneLeft();
  std::puts("waiting clients: ok");
}
