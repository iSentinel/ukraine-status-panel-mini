// Keeps the network library (lwIP of ESP8266 core 3.1.2) from using a
// connection after it was freed (issue 333).
//
// The library remembers the last 5 connections that both sides closed. When
// one more comes, it frees the oldest of them, by the time of the last packet
// that counts. A connection that the other side closed some seconds after the
// panel still has that old time, so it could be the one to go, although the
// library was working on it just then: it went on to send a packet from the
// freed memory (seen as an answer from port 0).
//
// The connection that is being closed is always the first in the list. Its
// time is set to now before the library looks for the oldest one.
// The authors of the library changed the same place in November 2026:
// https://github.com/d-a-v/esp82xx-nonos-linklayer, patches/time-wait.patch.
// With a core that has their change this file is no longer needed.
//
// The linker sends the calls here (--wrap in platformio.ini). The ESP32
// builds compile this file to nothing.
#if defined(ARDUINO_ARCH_ESP8266)
#include <lwip/priv/tcp_priv.h>

extern "C" void __real_tcp_kill_timewait(void);
extern "C" void __wrap_tcp_kill_timewait(void) {
  if (tcp_tw_pcbs) tcp_tw_pcbs->tmr = tcp_ticks;
  __real_tcp_kill_timewait();
}
#endif  // ARDUINO_ARCH_ESP8266
