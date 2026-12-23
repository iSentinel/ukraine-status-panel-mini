// BodyReadWatch.cpp - see BodyReadWatch.h. ESP8266 only: the ESP32 builds
// compile this file to nothing.
#if defined(ARDUINO_ARCH_ESP8266)
#include "BodyReadWatch.h"

namespace {

Stream* g_client = nullptr;           // the connection being watched
bodyread::Check g_check = nullptr;    // what to run before its body is read
bodyread::Body g_body = nullptr;      // hands over the body kept in memory
bodyread::Stop g_stop = nullptr;      // what to run when the core cannot take it

#if defined(USP_MINI_LOADER)
// The loader serves one small page and has almost no memory to spare, so
// it has no answer guard: its sends are never cut short here.
inline bool answerGone(const Print*) { return false; }
#else
Print* g_answerTo = nullptr;          // where the web server sends its answers
bodyread::Gone g_gone = nullptr;      // says when nobody reads them any more

// True when `to` is the web server's connection and its client has closed.
inline bool answerGone(const Print* to) {
  return to && to == g_answerTo && g_gone && g_gone();
}
#endif

}  // namespace

void bodyread::watch(Stream* client, Check check, Body body, Stop stop) {
  g_client = client;
  g_check = check;
  g_body = body;
  g_stop = stop;
}

#if !defined(USP_MINI_LOADER)
void bodyread::watchAnswers(Print* client, Gone gone) {
  g_answerTo = client;
  g_gone = gone;
}
#endif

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
    const bodyread::Body body = g_body;
    const bodyread::Stop stop = g_stop;
    bodyread::watch(nullptr, nullptr, nullptr, nullptr);
    if (!check(*self, len)) return 0;
    // The body read of the web server: a known length, no end mark.
    if (len > 0 && readUntilChar < 0 && to) {
      const size_t done = body ? body(*to, size_t(len)) : 0;
      if (done < size_t(len) && stop) stop(*self);
      return done;
    }
  }
  // An answer for a client that has already closed: no byte can be
  // written, so the send ends here instead of at its timeout. A client
  // that closes later, while the send below is under way, is not seen
  // here: that one send still ends at its timeout (BodyReadWatch.h).
  if (answerGone(to)) return 0;
  return __real__ZN6Stream11sendGenericEP5Printiij(self, to, len, readUntilChar,
                                                   timeoutMs);
}

#endif  // ARDUINO_ARCH_ESP8266
