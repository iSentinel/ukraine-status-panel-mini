#pragma once
// Host-only stand-in for the memory functions of the ESP32: they count the
// blocks and fail when a test asks for it. Never on target include paths.
#include <cstdlib>

constexpr unsigned MALLOC_CAP_SPIRAM = 1;

/** What the program did with the external memory. */
struct HostHeap {
  int calls = 0;    // blocks asked for, also without success
  int blocks = 0;   // blocks taken and not given back
  int failAt = 0;   // the call with this number fails, 0: none
};
inline HostHeap hostHeap;

inline void* heap_caps_malloc(size_t size, unsigned) {
  if (++hostHeap.calls == hostHeap.failAt) return nullptr;
  ++hostHeap.blocks;
  return std::malloc(size);
}
inline void heap_caps_free(void* memory) {
  if (memory) --hostHeap.blocks;
  std::free(memory);
}
