// Dropping closed connections whose other side is gone
// (src/ClosedConnections.h): which ones go, when, and that the list may
// change while it is read.
#include <cassert>
#include <cstdio>
#include <vector>
#include "ClosedConnections.h"

namespace {

// The two fields of a lwIP connection that the rule reads, and its state.
struct Connection {
  Connection* next;
  uint32_t tmr;
  bool closed;
};

constexpr uint32_t kLimit = 20;   // ticks of 500 ms: 10 seconds

// Runs the rule and gives the connections it dropped. A dropped one is
// spoiled, as freed memory would be.
std::vector<Connection*> dropped(Connection* first, uint32_t now) {
  std::vector<Connection*> out;
  closedconn::dropSilent(
      first, now, kLimit, [](const Connection& c) { return c.closed; },
      [&](Connection* c) {
        out.push_back(c);
        c->next = reinterpret_cast<Connection*>(1);
      });
  return out;
}

// Dropped exactly at the limit, not before.
void waitsForTheLimit() {
  Connection one{nullptr, 100, true};
  assert(dropped(&one, 100).empty());
  assert(dropped(&one, 100 + kLimit - 1).empty());
  assert(dropped(&one, 100 + kLimit).size() == 1);
}

// An open connection stays, however long it is silent (MQTT, AIDA64).
void openConnectionsStay() {
  Connection one{nullptr, 0, false};
  assert(dropped(&one, 1000000).empty());
}

// Several in a row, with others between them; an empty list is fine.
void wholeListIsRead() {
  Connection last{nullptr, 0, true};
  Connection fresh{&last, 95, true};
  Connection open{&fresh, 0, false};
  Connection second{&open, 0, true};
  Connection first{&second, 0, true};
  assert((dropped(&first, 100) == std::vector<Connection*>{&first, &second, &last}));
  assert(dropped(nullptr, 100).empty());
}

// The library's clock starts again from 0 after its largest number.
void clockMayWrap() {
  Connection one{nullptr, UINT32_MAX - 4, true};
  assert(dropped(&one, kLimit - 6).empty());
  assert(dropped(&one, kLimit - 5).size() == 1);
}

}  // namespace

int main() {
  waitsForTheLimit();
  openConnectionsStay();
  wholeListIsRead();
  clockMayWrap();
  std::puts("closed connections: all checks passed");
  return 0;
}
