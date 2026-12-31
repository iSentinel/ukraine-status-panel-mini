#pragma once
// Host stand-in for the chip's random numbers: a byte that the test knows.
#include <cstddef>
#include <cstring>
constexpr unsigned char kRandomByte = 0xA5;
inline void esp_fill_random(void* out, size_t size) { memset(out, kRandomByte, size); }
