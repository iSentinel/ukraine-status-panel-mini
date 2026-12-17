#pragma once
// Host-only stand-in for the ESP8266 sigma-delta generator, which drives the
// backlight (src/Gfx.cpp). The screen pictures have no backlight, so nothing
// is done here. Never on target include paths.
#include <cstdint>

inline void sigmaDeltaEnable() {}
inline void sigmaDeltaSetPrescaler(uint8_t) {}
inline void sigmaDeltaWrite(uint8_t, uint8_t) {}
inline bool sigmaDeltaIsPinAttached(uint8_t) { return false; }
inline void sigmaDeltaAttachPin(uint8_t) {}
inline void sigmaDeltaDetachPin(uint8_t) {}
