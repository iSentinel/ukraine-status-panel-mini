// TrustRef.h: which list of trusted certificates a request uses.
//
// The names of the lists (kAlertRoots, kWeatherRoots and so on) are the same
// on every board, only what stands behind a name differs:
//
// ESP8266: the number of a list in src/MiniTrustDer.h, where its
//          certificates are kept in binary form. The number needs no text,
//          so the PEM texts of src/MiniTrust.h stay out of the program
//          (issue 481: more than 15 KB of flash).
// ESP32:   the PEM text itself, which its TLS library reads.
#pragma once
#include <stdint.h>

namespace uspmini {
#if defined(ARDUINO_ARCH_ESP8266)
// 0 is no list: such a request fails. The compiler does not take a text or
// a plain number for a list by mistake.
enum class TrustRef : uint8_t {};
#else
using TrustRef = const char*;
#endif
}  // namespace uspmini
