#pragma once
// Host-only stand-in for flash string access; never on target include paths.
#include <cstdint>
#include <cstring>
#define PROGMEM
#define PSTR(s) (s)
#define strlen_P strlen
#define memcpy_P memcpy
#define snprintf_P snprintf
#define pgm_read_byte(p) (*(const unsigned char*)(p))
#define pgm_read_dword(p) (*(const uint32_t*)(p))
#define strncpy_P strncpy
#define strncmp_P strncmp
#ifndef strcmp_P
#define strcmp_P strcmp
#endif
