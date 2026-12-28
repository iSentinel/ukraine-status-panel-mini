// Host test of src/ConnectionEnds.h: the list of web page connections that
// ended badly (issue #330).
// Run: g++ -std=c++17 -Isrc tests/test_connection_ends.cpp -o t && ./t
#include <cassert>
#include <cstdio>

#include "ConnectionEnds.h"

namespace {

using connends::End;
using connends::Link;
using connends::Log;
using connends::Why;

End because(Why why, uint32_t bytes = 0) {
  End end;
  end.why = why;
  end.bytes = bytes;
  return end;
}

// The entry says who it was, how long it took and what kept the panel away.
void testEntry() {
  Log log;
  log.look(1000, '-');
  log.look(3500, 'A');   // an alert check ran for 2.5 s
  log.take(3500, 50123);
  log.look(3510, 'W');   // a shorter pause later does not replace it
  End end = because(Why::FileCut, 24576);
  end.link = Link::Lost;
  end.heap = 21000;
  end.block = 9000;
  log.note(3600, end);
  assert(log.count() == 1 && log.size() == 1);
  const End& kept = log.newest(0);
  assert(kept.why == Why::FileCut && kept.link == Link::Lost);
  assert(kept.port == 50123 && kept.bytes == 24576);
  assert(kept.heap == 21000 && kept.block == 9000);
  assert(kept.awayMs == 2500 && kept.download == 'A');
  assert(kept.atMs == 3600 && kept.openMs == 100);
}

// A longer pause while the connection is in hand counts.
void testLongerPauseLater() {
  Log log;
  log.look(100, '-');
  log.take(100, 1);
  log.look(110, '-');
  log.look(900, 'T');
  log.note(900, because(Why::ClientLeft));
  assert(log.newest(0).awayMs == 790 && log.newest(0).download == 'T');
}

// The first reason of a connection counts, and the next connection starts
// without anything of the one before.
void testOneEntryForOneConnection() {
  Log log;
  log.look(50, 'A');
  log.take(50, 7);
  log.note(60, because(Why::Refused));
  log.note(61, because(Why::RequestBroken));
  assert(log.count() == 1 && log.newest(0).why == Why::Refused);
  log.drop();
  log.note(62, because(Why::ClientLeft));   // no connection in hand
  assert(log.count() == 1);
  log.look(70, '-');
  log.take(70, 8);
  log.note(75, because(Why::ClientLeft));
  assert(log.count() == 2 && log.newest(0).port == 8);
  assert(log.newest(0).awayMs == 20 && log.newest(0).download == '-');
  assert(log.newest(1).port == 7);
}

// A connection that was put aside keeps its own story, whether it comes back
// or ends there.
void testAside() {
  Log log;
  log.look(100, '-');
  log.take(100, 7);
  log.putAside();
  log.drop();
  log.look(110, '-');
  log.take(110, 8);
  log.look(2110, 'A');                      // counts for both
  log.note(2111, because(Why::Refused));
  assert(log.newest(0).port == 8 && log.newest(0).awayMs == 2000);
  log.drop();
  log.look(2120, '-');
  log.takeBack();
  log.note(2130, because(Why::NothingSent));
  assert(log.newest(0).port == 7 && log.newest(0).openMs == 2030);
  assert(log.newest(0).awayMs == 2000 && log.newest(0).download == 'A');
  log.noteAside(2131, because(Why::MadeWay));   // nothing is aside any more
  assert(log.count() == 2);
  log.drop();
  log.take(3000, 9);
  log.putAside();
  log.drop();
  log.take(4000, 10);
  log.swapAside();
  log.noteAside(18001, because(Why::NothingSent));
  assert(log.count() == 3 && log.newest(0).port == 10 && log.newest(0).openMs == 14001);
  log.note(18002, because(Why::Refused));
  assert(log.newest(0).port == 9 && log.newest(0).openMs == 15002);
}

// Only the last ones are kept; the count goes on.
void testOldOnesGo() {
  Log log;
  for (uint16_t port = 1; port <= 10; ++port) {
    log.take(port, port);
    log.note(port, because(Why::NothingSent));
    log.drop();
  }
  assert(log.count() == 10 && log.size() == Log::kKept);
  for (uint8_t back = 0; back < Log::kKept; ++back) {
    assert(log.newest(back).port == 10 - back);
  }
}

// millis() starts again after 49.7 days.
void testClockWraps() {
  Log log;
  log.look(0xFFFFFEFFu, '-');
  log.look(0xFFFFFF00u, '-');
  log.take(0xFFFFFF00u, 1);
  log.look(0x100u, 'P');
  log.note(0x110u, because(Why::ClientLeft));
  assert(log.newest(0).awayMs == 0x200 && log.newest(0).openMs == 0x210);
}

}  // namespace

int main() {
  testEntry();
  testLongerPauseLater();
  testOneEntryForOneConnection();
  testAside();
  testOldOnesGo();
  testClockWraps();
  std::puts("test_connection_ends: OK");
}
