// Compile-check the isolated development adapter on ESP32; no caller and
// no route registration. Section GC removes unused code from released apps.
#include "BoardOtaEsp32.h"
#if defined(ARDUINO_ARCH_ESP32)
template class uspmini::BoardImageStaging<uspmini::BoardOtaEsp32>;
#endif
