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

// A build with -D USP_MINI_BODY_LIMIT=0 leaves the receive limits out (no
// published build does that now; it is kept for a board that runs out of
// room). The pure functions below stay, they are not linked then.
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
  NoMemory,    // the body fits the limit, but not into free memory now: 503
  // Rules for the request line and the headers (RequestRules.h):
  HeadersTooLarge,  // a line over 1 KB, or too many header lines: 431
  SlowRequest,      // the headers, or the whole body, took too long: 408
  FormRefused,      // a multipart form outside the firmware upload: 415
};

// Free memory of the panel when a body is about to be read.
// 64-bit, so that kAnyRoom holds any body a limit can allow.
struct Room {
  uint64_t freeHeap;      // all free memory, in bytes
  uint64_t largestBlock;  // the largest piece of it in one block
};

// Room that never limits: for a check of the length alone.
constexpr Room kAnyRoom = {UINT64_MAX, UINT64_MAX};

// Memory kept free on top of what a body takes (see hasRoom()).
constexpr uint32_t kBlockSpare = 512;
constexpr uint32_t kHeapSpare = 4096;

// True when a body of `length` bytes can be read without running out of
// memory. The ESP8266 core reads a body into one text in memory, which
// grows as the data arrives, and then copies it once more for the page:
// the body needs one block of its own size and twice its size in all.
// When memory runs out in the middle, the core waits for its full 5 s
// read timeout and drops the request, and the panel does nothing else in
// that time (alerts are shown late): a request that does not fit is
// therefore refused before any of it is read. The spares leave room for
// the network buffers that receive it and for the page's own work.
inline bool hasRoom(int64_t length, Room room) {
  if (length <= 0) return true;
  const uint64_t need = uint64_t(length);
  return room.largestBlock >= need + kBlockSpare &&
         room.freeHeap >= 2 * need + kHeapSpare;
}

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
//   room           the free memory of the panel now (hasRoom()).
inline Verdict check(int64_t contentLength, bool chunked, uint32_t limit,
                     Room room = kAnyRoom) {
  if (chunked) return Verdict::BadFraming;
  if (contentLength < 0) return Verdict::BadLength;
  if (contentLength > int64_t(limit)) return Verdict::TooLarge;
  if (!hasRoom(contentLength, room)) return Verdict::NoMemory;
  return Verdict::Accept;
}

// A short read can leave less than one scratch buffer in the drain budget.
inline uint32_t drainReadSize(uint32_t ready, uint32_t capacity, uint32_t remaining) {
  const uint32_t n = ready < capacity ? ready : capacity;
  return n < remaining ? n : remaining;
}

// The HTTP status code of a refusal (0 for Accept).
inline uint16_t statusCode(Verdict verdict) {
  switch (verdict) {
    case Verdict::TooLarge:   return 413;
    case Verdict::BadLength:  return 400;
    case Verdict::BadFraming: return 501;
    case Verdict::NoMemory:   return 503;
    case Verdict::HeadersTooLarge: return 431;
    case Verdict::SlowRequest:     return 408;
    case Verdict::FormRefused:     return 415;
    default:                  return 0;
  }
}

}  // namespace portalbody
