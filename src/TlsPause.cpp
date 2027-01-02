// TlsPause.cpp - see TlsPause.h. The ESP32 builds compile this file to
// nothing.
#if defined(ARDUINO_ARCH_ESP8266)
#include "TlsPause.h"

// Of the Arduino core: lets the system run if it had no turn for this long.
// Does nothing where a pause is not allowed.
extern "C" void optimistic_yield(uint32_t intervalUs);

// --wrap in platformio.ini sends the calls of the TLS library here;
// __real_br_ccopy() is the original.
extern "C" void __real_br_ccopy(uint32_t copy, void* to, const void* from, size_t size);
extern "C" void __wrap_br_ccopy(uint32_t copy, void* to, const void* from, size_t size) {
  __real_br_ccopy(copy, to, from, size);
  optimistic_yield(tlspause::kEveryUs);
}

void tlspause::chooseCurves(br_ssl_engine_context& engine) {
  // The library keeps only the address, so the list has to stay.
  static br_ec_impl curves;
  curves = br_ec_all_m15;
  curves.supported_curves &= ~(uint32_t(1) << BR_EC_curve25519);
  br_ssl_engine_set_ec(&engine, &curves);
}
#endif
