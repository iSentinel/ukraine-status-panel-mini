// Host test of BodyCopy.h: the body copy of the ESP8266 web page stops at
// once when memory runs out, instead of waiting out the 5 s read timeout
// (Ultra run of PR 93: 8 KB of settings, no answer after 5.08 s, alerts
// 4.4 s late).
// Build and run: python3 tools/run_host_tests.py (or g++ -std=c++17 -I src).
#include "BodyCopy.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

// A client that has `total` bytes, of which `perCall` are ready at a time;
// `gapEvery` > 0 makes every so many calls of available() find nothing.
struct FakeClient {
  size_t total;
  size_t perCall;
  int gapEvery = 0;
  size_t sent = 0;
  int calls = 0;
  int available() {
    ++calls;
    if (gapEvery && calls % gapEvery == 0) return 0;
    const size_t left = total - sent;
    return int(left < perCall ? left : perCall);
  }
  bool readFails = false;   // says bytes are ready, but read() gives none
  int read(uint8_t* buf, size_t len) {
    if (readFails) return 0;
    memset(buf, 'x', len);
    sent += len;
    return int(len);
  }
};

// A text that takes at most `room` bytes, like a String without memory.
struct FakeText {
  size_t room;
  std::string data;
  size_t write(const uint8_t* buf, size_t len) {
    if (data.size() + len > room) return 0;   // String::concat fails whole
    data.append(reinterpret_cast<const char*>(buf), len);
    return len;
  }
};

// A clock that moves 1 ms on every wait.
struct Clock {
  uint32_t ms = 0;
};

// A slow client: one byte, then nothing for `everyMs`, then the next byte.
struct Trickle {
  const Clock& clock;
  uint32_t everyMs;
  uint32_t nextMs = 0;
  size_t sent = 0;
  int available() { return clock.ms >= nextMs ? 1 : 0; }
  int read(uint8_t* buf, size_t len) {
    if (clock.ms < nextMs || len == 0) return 0;
    buf[0] = 'x';
    ++sent;
    nextMs = clock.ms + everyMs;
    return 1;
  }
};

constexpr uint32_t kIdleMs = 5000;    // the core's read timeout
constexpr uint32_t kTotalMs = 3000;   // the whole body (BodyReadWatch.cpp)

// Runs copyBody with the test clock: each wait moves it by 1 ms.
template <class From>
size_t copy(From& from, FakeText& text, size_t len, Clock& clock,
            bodycopy::End& end, uint32_t totalMs = kTotalMs) {
  return bodycopy::copyBody(from, text, len, kIdleMs, totalMs, end,
                            [&] { return clock.ms; }, [&] { ++clock.ms; });
}

}  // namespace

using bodycopy::End;

// The whole body fits: every byte is copied, nothing is reported.
static void testCopiesAll() {
  FakeClient client{8192, 536};
  FakeText text{100000, {}};
  Clock clock;
  End end = End::Full;
  const size_t done = copy(client, text, 8192, clock, end);
  assert(done == 8192 && text.data.size() == 8192 && end == End::Done);
}

// Memory runs out after 3 KB: the copy stops at once (no wait at all) and
// says so; the core loop waited 5000 ms here.
static void testStopsWhenFull() {
  FakeClient client{8192, 536};
  FakeText text{3000, {}};
  Clock clock;
  End end = End::Done;
  const size_t done = copy(client, text, 8192, clock, end);
  assert(end == End::Full);
  assert(done < 3000);
  assert(clock.ms == 0);
}

// A client that stops sending: the copy ends after the read timeout, as
// the core's, and that is not a lack of memory. (A total limit longer than
// the idle timeout, so that the idle timeout is what ends it.)
static void testClientGoesQuiet() {
  FakeClient client{1000, 100};
  FakeText text{100000, {}};
  Clock clock;
  End end = End::Done;
  const size_t done = copy(client, text, 8192, clock, end, 60000);
  assert(done == 1000 && end == End::Quiet);
  assert(clock.ms == kIdleMs);
}

// Short gaps between pieces do not end the copy, and it never reads more
// than the body length even when more is ready.
static void testGapsAndLength() {
  FakeClient client{10000, 700, 3};
  FakeText text{100000, {}};
  Clock clock;
  End end = End::Full;
  const size_t done = copy(client, text, 8192, clock, end);
  assert(done == 8192 && client.sent == 8192 && end == End::Done);
}

// The client says bytes are ready, but read() gives none (reviewer's case
// on PR 93): the copy still waits between tries and ends after the idle
// timeout, instead of spinning without a pause.
static void testReadGivesNothing() {
  FakeClient client{1000, 100};
  client.readFails = true;
  FakeText text{100000, {}};
  Clock clock;
  End end = End::Done;
  const size_t done = copy(client, text, 1000, clock, end, 60000);
  assert(done == 0 && end == End::Quiet);
  assert(clock.ms == kIdleMs);
}

// Issue #95: a byte every second never trips the 5 s idle timeout. Before,
// a 1000-byte body took 1000 s like that, with the panel stuck in the read.
// Now the copy ends when the whole body has taken kTotalMs.
static void testSlowClientIsLate() {
  Clock clock;
  Trickle client{clock, 1000};
  FakeText text{100000, {}};
  End end = End::Done;
  const size_t done = copy(client, text, 1000, clock, end);
  assert(end == End::Late);
  assert(clock.ms == kTotalMs);
  assert(done == 3);   // the bytes at 0, 1000 and 2000 ms
}

// The limit is on the whole body: a body that ends just before it passes.
static void testSlowButInTime() {
  Clock clock;
  Trickle client{clock, 999};
  FakeText text{100000, {}};
  End end = End::Late;
  const size_t done = copy(client, text, 4, clock, end);   // last byte at 2997 ms
  assert(done == 4 && end == End::Done);
}

int main() {
  testCopiesAll();
  testStopsWhenFull();
  testClientGoesQuiet();
  testGapsAndLength();
  testReadGivesNothing();
  testSlowClientIsLate();
  testSlowButInTime();
  std::puts("test_body_copy: OK");
  return 0;
}
