// BodyReadWatch.cpp - see BodyReadWatch.h. ESP8266 only: the ESP32 builds
// compile this file to nothing.
#if defined(ARDUINO_ARCH_ESP8266)
#include "BodyReadWatch.h"

namespace {

Stream* g_client = nullptr;           // the connection being watched
bodyread::Check g_check = nullptr;    // what to run before its body is read
bodyread::Stop g_stop = nullptr;      // what to run when a body is cut short

}  // namespace

void bodyread::watch(Stream* client, Check check, Stop stop) {
  g_client = client;
  g_check = check;
  g_stop = stop;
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
    const bodyread::Stop onStop = g_stop;
    bodyread::watch(nullptr, nullptr, nullptr);
    if (!check(*self, len)) return 0;
    // The body read of the web server: a known length, no end mark.
    if (len > 0 && readUntilChar < 0 && to) {
      bodycopy::End end = bodycopy::End::Done;
      const size_t done = bodycopy::copyBody(
          *self, *to, size_t(len), timeoutMs, bodyread::kBodyTotalMs, end,
          [] { return uint32_t(millis()); }, [] { delay(1); });
      // Cut short by the panel: answer it. The total limit (3 s) is shorter
      // than the core's idle timeout (5 s), so a client that goes quiet
      // ends as Late too. Quiet could only happen with a shorter idle
      // timeout; then the core sees a short body and drops it, as before.
      const bool cut = end == bodycopy::End::Full || end == bodycopy::End::Late;
      if (cut && onStop) onStop(*self, end);
      return done;
    }
  }
  return __real__ZN6Stream11sendGenericEP5Printiij(self, to, len, readUntilChar,
                                                   timeoutMs);
}

#endif  // ARDUINO_ARCH_ESP8266
