// PortalBodyLimit.h - may the web page read the body of a request?
//
// Every address of the web page has a receive limit: the largest body, in
// bytes, that it reads (the maxBody column of kRoutes in WebPortal.cpp).
// The web server of the Arduino core reads the whole body of a request
// into memory before any page code runs, as long as its Content-Length
// says. So the check here runs earlier: after the headers have arrived and
// before the first byte of the body is read (see "receive limits" in
// WebPortal.cpp).
//
// Pure functions, no Arduino types, so that tests/test_portal_body_limit.cpp
// builds them on a computer.
#pragma once
#include <stdint.h>

// A build with -D USP_MINI_BODY_LIMIT=0 leaves the receive limits out: the
// full SDC2 and C2 builds have no room for them in their program slot
// (owner's choice of 17.12.2026). The pure functions below stay, they are
// not linked then.
#ifndef USP_MINI_BODY_LIMIT
#define USP_MINI_BODY_LIMIT 1
#endif

namespace portalbody {

// What happens to a request.
enum class Verdict : uint8_t {
  Accept,      // the body fits: the request goes on as before
  TooLarge,    // Content-Length is over the limit of the address: 413
  BadLength,   // Content-Length is below zero: 400
  BadFraming,  // the body is sent in pieces (Transfer-Encoding): 501
};

// Checks how long the body is, before it is read.
//   contentLength  the length as the core has read it from the
//                  Content-Length header: the number the core is about to
//                  read. 0 when the request has none. When a request has
//                  the header twice, the core keeps the last one; the check
//                  sees the same number. A header that is not a number
//                  ("abc") gives 0 and the core reads nothing.
//   chunked        true when the request has a Transfer-Encoding header.
//                  The core understands none of them (it would read the
//                  body as if it had none), so any value is refused.
//   limit          the receive limit of the address, in bytes.
inline Verdict check(int64_t contentLength, bool chunked, uint32_t limit) {
  if (chunked) return Verdict::BadFraming;
  if (contentLength < 0) return Verdict::BadLength;
  if (contentLength > int64_t(limit)) return Verdict::TooLarge;
  return Verdict::Accept;
}

// The HTTP status code of a refusal (0 for Accept).
inline uint16_t statusCode(Verdict verdict) {
  switch (verdict) {
    case Verdict::TooLarge:   return 413;
    case Verdict::BadLength:  return 400;
    case Verdict::BadFraming: return 501;
    default:                  return 0;
  }
}

}  // namespace portalbody
