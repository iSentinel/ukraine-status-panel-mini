// BodyCopy.h - copies the body of a request into memory, and stops at once
// when the memory runs out (ESP8266 web page, BodyReadWatch.cpp).
//
// Why: the ESP8266 core 3.1.2 reads a body into a String with
// Stream::sendGeneric(). That loop asks the String how much it can take,
// and the String always says 32767 bytes. When the String cannot grow (no
// free memory), it takes nothing, and the loop keeps trying until its read
// timeout (5 s) runs out, while the panel does nothing else: alerts are
// shown late. copyBody() does the same copy but stops at the first byte the
// destination does not take.
//
// A template without Arduino types, so that tests/test_body_copy.cpp builds
// it on a computer.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace bodycopy {

// Copies `len` bytes from `from` to `to` and returns how many were copied.
//   from      has available() (bytes ready now, <= 0 for none) and
//             read(uint8_t*, size_t) (bytes read, <= 0 for none).
//   to        has write(const uint8_t*, size_t), which returns how many
//             bytes it took.
//   timeoutMs the longest wait without any byte arriving, as the core's.
//   full      set to true when `to` took less than it was given.
//   now       returns the time in milliseconds (millis()).
//   wait      waits a moment and lets the network run (delay(1)).
template <class From, class To, class Now, class Wait>
size_t copyBody(From& from, To& to, size_t len, uint32_t timeoutMs, bool& full,
                Now now, Wait wait) {
  uint8_t piece[128];
  size_t done = 0;
  uint32_t lastData = now();
  full = false;
  while (done < len) {
    const int ready = from.available();
    int got = 0;
    if (ready > 0) {
      size_t wanted = len - done;
      if (wanted > size_t(ready)) wanted = size_t(ready);
      if (wanted > sizeof(piece)) wanted = sizeof(piece);
      got = from.read(piece, wanted);
    }
    // Nothing arrived: either nothing was ready, or the client said bytes
    // were ready but gave none. Both count toward the same idle timeout,
    // and both let the network run, so the loop can never spin.
    if (got <= 0) {
      if (now() - lastData >= timeoutMs) break;   // the client went quiet
      wait();
      continue;
    }
    const size_t taken = to.write(piece, size_t(got));
    done += taken;
    if (taken < size_t(got)) {   // no free memory: stop now, not after 5 s
      full = true;
      break;
    }
    lastData = now();
  }
  return done;
}

}  // namespace bodycopy
