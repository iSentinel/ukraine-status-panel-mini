// KeepAliveGuard.cpp - see KeepAliveGuard.h. The ESP32 builds compile this
// file to nothing.
#if defined(ARDUINO_ARCH_ESP8266)
#include "KeepAliveGuard.h"
#include <stddef.h>

extern "C" unsigned long millis();   // of the Arduino core

// The library has no public description. The layout below was read from the
// machine code of exactly this version, so another one must not build.
#if !defined(NONOSDK22x_190703)
#error "KeepAliveGuard.cpp knows only the Wi-Fi library NONOSDK22x_190703"
#endif

// The function of the library that sends the keep-alive message.
extern "C" void pm_send_nullfunc(int asleep, int waitsForAnswer);

namespace {

constexpr int kHeaderBytes = 24;       // a keep-alive message is only a header
constexpr size_t kFlagWords = 8;
constexpr uintptr_t kSenderBytes = 0x1b0;  // code size of pm_send_nullfunc

// Where the bytes of a message are, for the radio.
struct Descriptor {
  uint32_t lengths;
  uint8_t* data;
  Descriptor* next;
};

// A message as the library keeps it.
struct Frame {
  void* packet;
  Descriptor* first;
  Descriptor* last;
  uint32_t parts;
  uint8_t* data;
  uint16_t headerBytes;
  uint16_t bodyBytes;
  uint32_t reserved;
  void* rate;
  Frame* next;
  uint32_t* flags;
};
// On a computer (host test) pointers are longer, so only the panel checks.
static_assert(sizeof(void*) != 4 ||
                  (sizeof(Descriptor) == 12 && offsetof(Descriptor, data) == 4 &&
                   sizeof(Frame) == 40 && offsetof(Frame, first) == 4 &&
                   offsetof(Frame, data) == 16 && offsetof(Frame, headerBytes) == 20 &&
                   offsetof(Frame, rate) == 28 && offsetof(Frame, flags) == 36),
              "the layout of the Wi-Fi library");

// The spare message. The library writes into it like into any other one.
alignas(4) uint8_t g_header[kHeaderBytes];
uint32_t g_flags[kFlagWords];
Descriptor g_descriptor = {0, g_header, nullptr};
Frame g_spare = {nullptr, &g_descriptor, &g_descriptor, 1,       g_header, 0,
                 0,       0,             nullptr,       nullptr, g_flags};
uint32_t g_skipped = 0;
keepalive::SkipRun g_run;

// True when the call came from pm_send_nullfunc. Every other function of the
// library handles "no buffer" itself, and some keep the message for later:
// they must never get the spare one.
bool fromKeepAlive(const void* caller) {
  return uintptr_t(caller) - uintptr_t(&pm_send_nullfunc) < kSenderBytes;
}

}  // namespace

uint32_t keepalive::skipped() {
  return g_skipped;
}

bool keepalive::connectionDead() {
  return g_run.dead(millis());
}

void keepalive::connectionLost() {
  g_run.reset();
}

// --wrap in platformio.ini sends every call of the two functions below here;
// __real_<name> is the original.

// Gives a buffer for a message, or nullptr when none is free. `body` gets
// the address right after the header.
extern "C" Frame* __real_ieee80211_getmgtframe(uint8_t** body, int header, int payload);
// noinline: it must stay a real call, or its return address is not the
// caller's any more.
extern "C" __attribute__((noinline)) Frame* __wrap_ieee80211_getmgtframe(uint8_t** body, int header,
                                                                         int payload) {
  Frame* const frame = __real_ieee80211_getmgtframe(body, header, payload);
  if (frame || header != kHeaderBytes || payload != 0) return frame;
  if (!fromKeepAlive(__builtin_return_address(0))) return nullptr;
  *body = g_header + kHeaderBytes;
  return &g_spare;
}

// Hands a message over for sending. The spare one ends here.
extern "C" int __real_ppTxPkt(Frame* frame);
extern "C" int __wrap_ppTxPkt(Frame* frame) {
  if (frame != &g_spare) return __real_ppTxPkt(frame);
  g_skipped++;
  g_run.note(millis());
  return 0;
}

#endif  // ARDUINO_ARCH_ESP8266
