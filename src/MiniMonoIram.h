#pragma once
#include <stdint.h>

// Experimental Ultra build only. The standard ESP8266 build has no
// second heap. ESP32 keeps its own TLS buffers.
#ifndef USP_MINI_MONO_IRAM
#define USP_MINI_MONO_IRAM 0
#endif
#if USP_MINI_MONO_IRAM && defined(ARDUINO_ARCH_ESP32)
#error "USP_MINI_MONO_IRAM is an ESP8266 diagnostic only"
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
#if USP_MINI_MONO_IRAM
// Last monobank attempt. The difference includes TX and allocator overhead.
inline uint32_t lastBlock = 0;
inline uint32_t lastUsed = 0;
#endif
}  // namespace monoiram
}  // namespace uspmini
