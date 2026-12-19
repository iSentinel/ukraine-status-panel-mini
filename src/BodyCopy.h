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

// Why a copy stopped.
enum class End : uint8_t {
  Done,    // all `len` bytes were copied
  Quiet,   // no byte arrived for `idleMs`: the client went quiet
  Late,    // the whole body took longer than `totalMs` (issue #95)
  Full,    // `to` took less than it was given: no free memory
};

// Copies `len` bytes from `from` to `to` and returns how many were copied.
//   from      has available() (bytes ready now, <= 0 for none) and
//             read(uint8_t*, size_t) (bytes read, <= 0 for none).
//   to        has write(const uint8_t*, size_t), which returns how many
//             bytes it took.
//   idleMs    the longest wait without any byte arriving, as the core's.
//   totalMs   the longest time for the whole body. Without it a client
//             that sends one byte every few seconds could keep the panel
//             reading (and not checking alerts) for as long as it likes.
//   end       set to why the copy stopped (End above).
//   now       returns the time in milliseconds (millis()).
//   wait      waits a moment and lets the network run (delay(1)).
template <class From, class To, class Now, class Wait>
size_t copyBody(From& from, To& to, size_t len, uint32_t idleMs, uint32_t totalMs,
                End& end, Now now, Wait wait) {
  uint8_t piece[128];
  size_t done = 0;
  const uint32_t start = now();
  uint32_t lastData = start;
  end = End::Done;
  while (done < len) {
    if (now() - start >= totalMs) {   // checked before every try: no way round it
      end = End::Late;
      break;
    }
    const int ready = from.available();
    int got = 0;
    if (ready > 0) {
      size_t wanted = len - done;
      if (wanted > size_t(ready)) wanted = size_t(ready);
      if (wanted > sizeof(piece)) wanted = sizeof(piece);
      got = from.read(piece, wanted);
    }
    // Nothing arrived (none ready, or ready but read() gave none): count
    // toward the idle timeout and let the network run, so it never spins.
    if (got <= 0) {
      if (now() - lastData >= idleMs) {   // the client went quiet
        end = End::Quiet;
        break;
      }
      wait();
      continue;
    }
    const size_t taken = to.write(piece, size_t(got));
    done += taken;
    if (taken < size_t(got)) {   // no free memory: stop now, not after 5 s
      end = End::Full;
      break;
    }
    lastData = now();
  }
  return done;
}

}  // namespace bodycopy
