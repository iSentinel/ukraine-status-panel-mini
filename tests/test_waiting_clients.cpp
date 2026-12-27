// Host test of src/WaitingClients.h: connections that wait for the web page
// give their memory back to an alert check (issue #307).
// Run: g++ -std=c++17 -Isrc tests/test_waiting_clients.cpp -o t && ./t
#include <cassert>
#include <cstdio>
#include <deque>

#include "WaitingClients.h"

namespace {

using waitingclients::Room;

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
  int newcomers = 0;              // how many take a place that became free
  int aborted = 0;
  bool hasClient() const { return !waiting.empty(); }
  Client accept() {
    const uint32_t held = waiting.front();
    waiting.pop_front();
    if (newcomers) {
      --newcomers;
      waiting.push_back(held);
      freeBytes -= held;
    }
    return Client(held, aborted);
  }
};

constexpr uint8_t kMost = 2;           // as on the panel (platformio.ini)
constexpr Room kNeed{28000, 6400};
uint32_t largestBlock = 20000;

int close(Server& server, const Room& need = kNeed) {
  return waitingclients::closeWaiting(server, need, kMost,
                                      [] { return Room(freeBytes, largestBlock); });
}

// Enough memory: a browser that waits for its answer is left alone.
void testEnoughMemory() {
  Server server{{2500, 2500}};
  freeBytes = 28000;
  assert(close(server) == 0);
  freeBytes = 0;
  assert(close(server, Room()) == 0);   // no room is asked for
  assert(server.waiting.size() == 2 && server.aborted == 0);
}

// Only as many as needed, the oldest first.
void testStopsWhenThereIsRoom() {
  Server server{{3000, 700}};
  freeBytes = 25000;
  assert(close(server) == 1 && freeBytes == 28000);
  assert(server.waiting.size() == 1 && server.waiting.front() == 700);
  assert(server.aborted == 1);
}

// Enough in all, but in pieces that are too small.
void testSmallPieces() {
  Server server{{2500, 2500}};
  freeBytes = 30000;
  largestBlock = 6000;
  assert(close(server) == 2);
  largestBlock = 20000;
}

// None left and still short: it ends, the check is refused as before.
void testNoneLeft() {
  Server server{{100}};
  freeBytes = 20000;
  assert(close(server) == 1);
  assert(close(server) == 0);
}

// Each closed connection is replaced at once: the check waits for two of
// them at most, and for fewer when the memory is back.
void testNewcomers() {
  Server server{{2300, 2300}, 1000};
  freeBytes = 23500;
  assert(close(server) == 2 && server.aborted == 2);
  assert(server.waiting.size() == 2);
  Server last{{2300, 2300}, 1};
  freeBytes = 25700;
  largestBlock = 20000;
  assert(close(last) == 2 && last.waiting.size() == 1);
  Server one{{2300, 2300}, 0};
  freeBytes = 25700;
  assert(close(one) == 1 && one.waiting.size() == 1);
}

}  // namespace

int main() {
  testEnoughMemory();
  testStopsWhenThereIsRoom();
  testSmallPieces();
  testNoneLeft();
  testNewcomers();
  std::puts("waiting clients: ok");
}
