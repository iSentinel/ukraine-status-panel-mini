// BodyReadWatch.cpp - see BodyReadWatch.h. ESP8266 only: the ESP32 builds
// compile this file to nothing.
#if defined(ARDUINO_ARCH_ESP8266)
#include "BodyReadWatch.h"

namespace {

Stream* g_client = nullptr;           // the connection being watched
bodyread::Check g_check = nullptr;    // what to run before its body is read

}  // namespace

void bodyread::watch(Stream* client, Check check) {
  g_client = client;
  g_check = check;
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
    g_client = nullptr;
    g_check = nullptr;
    if (!check(*self, len)) return 0;
  }
  return __real__ZN6Stream11sendGenericEP5Printiij(self, to, len, readUntilChar,
                                                   timeoutMs);
}

#endif  // ARDUINO_ARCH_ESP8266
