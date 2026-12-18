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

}  // namespace

// The whole body fits: every byte is copied, nothing is reported.
static void testCopiesAll() {
  FakeClient client{8192, 536};
  FakeText text{100000, {}};
  Clock clock;
  bool full = true;
  const size_t done = bodycopy::copyBody(client, text, 8192, 5000, full,
                                         [&] { return clock.ms; }, [&] { ++clock.ms; });
  assert(done == 8192 && text.data.size() == 8192 && !full);
}

// Memory runs out after 3 KB: the copy stops at once (no wait at all) and
// says so; the core loop waited 5000 ms here.
static void testStopsWhenFull() {
  FakeClient client{8192, 536};
  FakeText text{3000, {}};
  Clock clock;
  bool full = false;
  const size_t done = bodycopy::copyBody(client, text, 8192, 5000, full,
                                         [&] { return clock.ms; }, [&] { ++clock.ms; });
  assert(full);
  assert(done < 3000);
  assert(clock.ms == 0);
}

// A client that stops sending: the copy ends after the read timeout, as
// the core's, and that is not a lack of memory.
static void testClientGoesQuiet() {
  FakeClient client{1000, 100};
  FakeText text{100000, {}};
  Clock clock;
  bool full = true;
  const size_t done = bodycopy::copyBody(client, text, 8192, 5000, full,
                                         [&] { return clock.ms; }, [&] { ++clock.ms; });
  assert(done == 1000 && !full);
  assert(clock.ms == 5000);
}

// Short gaps between pieces do not end the copy, and it never reads more
// than the body length even when more is ready.
static void testGapsAndLength() {
  FakeClient client{10000, 700, 3};
  FakeText text{100000, {}};
  Clock clock;
  bool full = true;
  const size_t done = bodycopy::copyBody(client, text, 8192, 5000, full,
                                         [&] { return clock.ms; }, [&] { ++clock.ms; });
  assert(done == 8192 && client.sent == 8192 && !full);
}

// The client says bytes are ready, but read() gives none (reviewer's case
// on PR 93): the copy still waits between tries and ends after the idle
// timeout, instead of spinning without a pause.
static void testReadGivesNothing() {
  FakeClient client{1000, 100};
  client.readFails = true;
  FakeText text{100000, {}};
  Clock clock;
  bool full = true;
  const size_t done = bodycopy::copyBody(client, text, 1000, 5000, full,
                                         [&] { return clock.ms; }, [&] { ++clock.ms; });
  assert(done == 0 && !full);
  assert(clock.ms == 5000);
}

int main() {
  testCopiesAll();
  testStopsWhenFull();
  testClientGoesQuiet();
  testGapsAndLength();
  testReadGivesNothing();
  std::puts("test_body_copy: OK");
  return 0;
}
