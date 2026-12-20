// Host test of PortalBodyLimit.h: the receive limits of the web page.
// Build and run: python3 tools/run_host_tests.py (or g++ -std=c++17 -I src).
#include "PortalBodyLimit.h"
#include <cassert>
#include <cstdio>

using portalbody::Verdict;
using portalbody::check;
using portalbody::statusCode;

// The edges of a limit: one byte below, the limit itself, one byte above.
static void testEdges() {
  const uint32_t limits[] = {0, 64, 128, 512, 8192};
  for (uint32_t limit : limits) {
    if (limit > 0) assert(check(int64_t(limit) - 1, false, limit) == Verdict::Accept);
    assert(check(limit, false, limit) == Verdict::Accept);
    assert(check(int64_t(limit) + 1, false, limit) == Verdict::TooLarge);
  }
}

// A request without a body (no Content-Length, or a header that is not a
// number, which the core reads as 0) passes, also on an address that takes
// no body at all.
static void testNoBody() {
  assert(check(0, false, 0) == Verdict::Accept);
  assert(check(0, false, 8192) == Verdict::Accept);
}

// A length below zero ("-1" in the header) is refused, and so are numbers
// far above any limit, the largest ones included.
static void testOddLengths() {
  assert(check(-1, false, 8192) == Verdict::BadLength);
  assert(check(INT32_MIN, false, 8192) == Verdict::BadLength);
  assert(check(INT32_MAX, false, 8192) == Verdict::TooLarge);
  assert(check(INT64_MAX, false, UINT32_MAX) == Verdict::TooLarge);
  assert(check(int64_t(UINT32_MAX), false, UINT32_MAX) == Verdict::Accept);
}

// Transfer-Encoding is refused whatever the length, also with none.
static void testChunked() {
  assert(check(0, true, 8192) == Verdict::BadFraming);
  assert(check(10, true, 8192) == Verdict::BadFraming);
  assert(check(-1, true, 8192) == Verdict::BadFraming);
  assert(check(100000, true, 8192) == Verdict::BadFraming);
}

// A body that fits its limit but not into free memory is refused with 503
// before it is read: it needs one block of its size plus 512 bytes and
// twice its size plus 4096 bytes in all (hasRoom()).
static void testRoom() {
  using portalbody::Room;
  const Room enough = {2 * 8192 + 4096, 8192 + 512};
  assert(check(8192, false, 8192, enough) == Verdict::Accept);
  const Room smallBlock = {2 * 8192 + 4096, 8192 + 511};
  assert(check(8192, false, 8192, smallBlock) == Verdict::NoMemory);
  const Room smallHeap = {2 * 8192 + 4095, 8192 + 512};
  assert(check(8192, false, 8192, smallHeap) == Verdict::NoMemory);
  // An Ultra in the middle of a fetch (largest block 6 KB) still takes a
  // short message, and a request without a body needs no room at all.
  const Room busy = {20000, 6000};
  assert(check(512, false, 512, busy) == Verdict::Accept);
  assert(check(8192, false, 8192, busy) == Verdict::NoMemory);
  assert(check(0, false, 8192, Room{0, 0}) == Verdict::Accept);
  // The length checks come first: an oversize body is 413, not 503.
  assert(check(8193, false, 8192, Room{0, 0}) == Verdict::TooLarge);
  assert(check(-1, false, 8192, Room{0, 0}) == Verdict::BadLength);
}

// The status codes of the answers.
static void testStatusCodes() {
  assert(statusCode(Verdict::Accept) == 0);
  assert(statusCode(Verdict::TooLarge) == 413);
  assert(statusCode(Verdict::BadLength) == 400);
  assert(statusCode(Verdict::BadFraming) == 501);
  assert(statusCode(Verdict::NoMemory) == 503);
}

static void testDrainBudget() {
  const uint32_t sizes[] = {0, 1, 2, 63, 64, 65, 512, 65535};
  for (uint32_t left = 0; left <= 16384; ++left) {
    for (uint32_t ready : sizes) {
      const uint32_t n = portalbody::drainReadSize(ready, 64, left);
      assert(n <= ready && n <= 64 && n <= left);
      assert(n == ready || n == 64 || n == left);
    }
  }
  assert(portalbody::drainReadSize(512, 64, 1) == 1);
  assert(portalbody::drainReadSize(512, 16, 17) == 16);
}

int main() {
  testDrainBudget();
  testEdges();
  testNoBody();
  testOddLengths();
  testChunked();
  testRoom();
  testStatusCodes();
  std::puts("test_portal_body_limit: OK");
  return 0;
}
