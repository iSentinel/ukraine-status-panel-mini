#pragma once
#include <stdint.h>

// monobank on the ESP8266 (docs/ULTRA_MONOBANK_IRAM.md). On in the panel
// builds of platformio.ini, which give the chip a second heap in IRAM.
// A build without the flag never asks monobank. ESP32 keeps its own TLS
// buffers.
#ifndef USP_MINI_MONO_IRAM
#define USP_MINI_MONO_IRAM 0
#endif
// monobank is a source of the currency screen only: a build without that
// screen (-D USP_MINI_CURRENCY=0) needs none of this code.
#if defined(USP_MINI_CURRENCY) && !USP_MINI_CURRENCY
#undef USP_MINI_MONO_IRAM
#define USP_MINI_MONO_IRAM 0
#endif
#if USP_MINI_MONO_IRAM && defined(ARDUINO_ARCH_ESP32)
#error "USP_MINI_MONO_IRAM is for the ESP8266 only"
#endif

namespace uspmini {
namespace monoiram {
constexpr bool enabled = USP_MINI_MONO_IRAM != 0;
constexpr uint16_t initialRx = 9216;
constexpr uint16_t maxRx = 10240;

// ESP8266 core 3.1.2, WiFiClientSecureCtx::setBufferSizes and _alloc_iobuf.
// Both buffers prefer IRAM. Require one block for both plus allocator
// metadata, control blocks and margin. Never add IRAM bytes to free DRAM.
constexpr uint32_t requiredBlock(uint16_t rx) {
  return uint32_t(rx) + 325 + 512 + 85 + 1024;
}
constexpr bool fits(uint16_t rx, uint32_t block) {
  return (rx == initialRx || rx == maxRx) && block >= requiredBlock(rx);
}
constexpr uint16_t next(uint16_t rx, bool tooLarge) {
  return tooLarge ? maxRx : rx;
}
constexpr uint32_t usedDuringConnect(uint32_t before, uint32_t after) {
  return before > after ? before - after : 0;
}
// True when free IRAM went down by at least the receive buffer, so that
// buffer really sits in IRAM. If IRAM was short, the core quietly puts it
// in normal memory (DRAM) instead, and only the small send buffer is in IRAM.
constexpr bool placedInIram(uint16_t rx, uint32_t used) {
  return used >= rx;
}
#if USP_MINI_MONO_IRAM
// Last monobank attempt. The difference includes TX and allocator overhead.
inline uint32_t lastBlock = 0;
inline uint32_t lastUsed = 0;
// Lowest free DRAM during the last rates request (0: not measured yet).
inline uint32_t lastDramMin = 0;
// The last connection was closed because its buffer was not in IRAM.
inline bool misplaced = false;
#endif
}  // namespace monoiram
}  // namespace uspmini
