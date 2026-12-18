// BodyReadWatch.cpp - see BodyReadWatch.h. ESP8266 only: the ESP32 builds
// compile this file to nothing.
#if defined(ARDUINO_ARCH_ESP8266) && !USP_DIAG_NO_WRAP
#include "BodyReadWatch.h"
#include "BodyCopy.h"

namespace {

Stream* g_client = nullptr;           // the connection being watched
bodyread::Check g_check = nullptr;    // what to run before its body is read
bodyread::Full g_full = nullptr;      // what to run when memory runs out

}  // namespace

void bodyread::watch(Stream* client, Check check, Full full) {
  g_client = client;
  g_check = check;
  g_full = full;
}

// The name below is how the compiler spells
//   size_t Stream::sendGeneric(Print* to, ssize_t len, int readUntilChar,
//                              unsigned int timeoutMs)
// of the pinned core 3.1.2 (Stream.h). --wrap makes every call of it reach
// __wrap_<name>, and __real_<name> the original. A core with another
// signature leaves __wrap_ unused and the link of __real_ fails, so a
// change cannot pass unnoticed.
extern "C" size_t __real__ZN6Stream11sendGenericEP5Printiij(
    Stream* self, Print* to, int len, int readUntilChar, unsigned int timeoutMs);

extern "C" size_t __wrap__ZN6Stream11sendGenericEP5Printiij(
    Stream* self, Print* to, int len, int readUntilChar, unsigned int timeoutMs) {
  // Only a read from the watched connection is checked, and only once:
  // the watch ends before the check runs.
  if (self == g_client && g_check) {
    const bodyread::Check check = g_check;
    const bodyread::Full onFull = g_full;
    bodyread::watch(nullptr, nullptr, nullptr);
    if (!check(*self, len)) return 0;
    // The body read of the web server: a known length, no end mark.
    if (len > 0 && readUntilChar < 0 && to) {
      bool full = false;
      const size_t done = bodycopy::copyBody(
          *self, *to, size_t(len), timeoutMs, full, [] { return uint32_t(millis()); },
          [] { delay(1); });
      if (full && onFull) onFull(*self);
      return done;
    }
  }
  return __real__ZN6Stream11sendGenericEP5Printiij(self, to, len, readUntilChar,
                                                   timeoutMs);
}

#endif  // ARDUINO_ARCH_ESP8266
