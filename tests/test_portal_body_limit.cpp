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

// The status codes of the answers.
static void testStatusCodes() {
  assert(statusCode(Verdict::Accept) == 0);
  assert(statusCode(Verdict::TooLarge) == 413);
  assert(statusCode(Verdict::BadLength) == 400);
  assert(statusCode(Verdict::BadFraming) == 501);
}

int main() {
  testEdges();
  testNoBody();
  testOddLengths();
  testChunked();
  testStatusCodes();
  std::puts("test_portal_body_limit: OK");
  return 0;
}
