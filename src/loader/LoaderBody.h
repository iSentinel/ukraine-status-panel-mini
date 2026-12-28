// LoaderBody.h — read the body of an answer: exactly the promised number of
// bytes, within a time limit.
//
// Two limits: the longest silence, and the time for the whole body. The
// second one also stops a server that sends one byte now and then.
//
// Pure: no Arduino types, so tests/test_loader_body.cpp runs it on a
// computer with a pretend connection and clock.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace loader {

struct BodyLimits {
  uint32_t silenceMs;   // longest wait for the next bytes
  uint32_t totalMs;     // for the whole body
};

// Read `size` bytes from `body` (available(), read(), connected()) and pass
// them on in pieces: take(data, length) returns false to stop. `now` gives
// milliseconds, `idle` waits a moment. True only when all bytes came and
// were taken.
template <typename Body, typename Take, typename Now, typename Idle>
bool readBody(Body& body, uint32_t size, const BodyLimits& limits, Take take, Now now, Idle idle) {
  uint8_t piece[512];
  uint32_t got = 0;
  const uint32_t start = now();
  uint32_t last = start;
  while (got < size) {
    const uint32_t time = now();
    if (time - last > limits.silenceMs || time - start > limits.totalMs) return false;
    bool waiting = body.available() > 0;
    if (!waiting && !body.connected()) {
      // The last bytes and the end of the connection can arrive together,
      // after the first question: so it is asked again (issue 445).
      waiting = body.available() > 0;
      if (!waiting) return false;
    }
    const size_t want = size - got < sizeof(piece) ? size - got : sizeof(piece);
    const int n = waiting ? body.read(piece, want) : 0;
    if (n > 0) {
      if (!take(piece, size_t(n))) return false;
      got += uint32_t(n);
      last = time;
    }
    idle();
  }
  return true;
}

}  // namespace loader
