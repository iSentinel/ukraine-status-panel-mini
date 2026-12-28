// Dropping closed connections whose other side is gone
// (src/ClosedConnections.h): which ones go, when, and that the list may
// change while it is read.
#include <cassert>
#include <cstdio>
#include <vector>
#include "ClosedConnections.h"

namespace {

using closedconn::kWaitMs;

// The fields of a lwIP connection that matter here, and its state.
struct Connection {
  Connection* next = nullptr;
  uint32_t lastack = 0;   // how much the other side has confirmed
  bool closed = true;
  uint32_t tmr = 0;       // lwIP's own time stamp: old, must play no part
};
using Watch = closedconn::Watch<Connection>;
using List = std::vector<Connection*>;

// One look at the list; gives the connections it dropped. A dropped one is
// spoiled, as freed memory would be.
List look(Watch& watch, Connection* first, uint32_t now) {
  List out;
  watch.run(
      first, now, [](const Connection& c) { return c.closed; },
      [&](Connection* c) {
        out.push_back(c);
        c->next = reinterpret_cast<Connection*>(1);
      });
  return out;
}

// The whole time is given from the first look, even when the other side
// had been silent long before the close.
void fullTimeAfterClose() {
  Watch watch;
  Connection one;
  const uint32_t closedAt = 5000000;   // `tmr` is 0: very old
  assert(look(watch, &one, closedAt).empty());
  assert(look(watch, &one, closedAt + kWaitMs - 1).empty());
  assert(look(watch, &one, closedAt + kWaitMs) == List{&one});
}

// A slow reader that confirms a part every 9 seconds stays for a minute and
// more; when it stops, it goes after the whole time.
void slowReaderStays() {
  Watch watch;
  Connection one;
  uint32_t now = 100000;
  for (int part = 0; part < 8; ++part, now += 9000) {
    one.lastack += 100;
    assert(look(watch, &one, now).empty());
  }
  now -= 9000;   // the last progress
  assert(look(watch, &one, now + kWaitMs - 1).empty());
  assert(look(watch, &one, now + kWaitMs) == List{&one});
}

// An open connection stays, however long it is silent (MQTT, AIDA64). Its
// time starts only when it is closed.
void openConnectionStays() {
  Watch watch;
  Connection one;
  one.closed = false;
  assert(look(watch, &one, 0).empty());
  assert(look(watch, &one, 1000000).empty());
  one.closed = true;
  assert(look(watch, &one, 1000001).empty());
  assert(look(watch, &one, 1000001 + kWaitMs) == List{&one});
}

// A new connection at the address of a freed one gets the whole time, seen
// between the two or not.
void reusedAddressStartsAgain() {
  Watch watch;
  Connection one;
  look(watch, &one, 0);
  one.lastack = 777;   // freed and used again between two looks
  assert(look(watch, &one, kWaitMs).empty());
  look(watch, nullptr, kWaitMs + 1);   // gone
  assert(look(watch, &one, 2 * kWaitMs + 1).empty());
  assert(look(watch, &one, 3 * kWaitMs + 1) == List{&one});
}

// Neighbours dropped in one look; with more than there are places the rest
// get their time afterwards.
void moreThanPlaces() {
  Watch watch;
  Connection all[Watch::kPlaces + 1];
  for (int i = 0; i < Watch::kPlaces; ++i) all[i].next = &all[i + 1];
  Connection* const rest = &all[Watch::kPlaces];
  assert(look(watch, all, 0).empty());
  assert(look(watch, all, kWaitMs).size() == Watch::kPlaces);
  assert(look(watch, rest, kWaitMs + 1).empty());
  assert(look(watch, rest, 2 * kWaitMs + 1) == List{rest});
}

// millis() starts again from 0 after 49.7 days.
void clockMayWrap() {
  Watch watch;
  Connection one;
  const uint32_t start = UINT32_MAX - 4;
  look(watch, &one, start);
  assert(look(watch, &one, start + kWaitMs - 1).empty());
  assert(look(watch, &one, start + kWaitMs) == List{&one});
}

}  // namespace

int main() {
  fullTimeAfterClose();
  slowReaderStays();
  openConnectionStays();
  reusedAddressStartsAgain();
  moreThanPlaces();
  clockMayWrap();
  std::puts("closed connections: all checks passed");
  return 0;
}
