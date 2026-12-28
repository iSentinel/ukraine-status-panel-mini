// AngleReduce.cpp - see AngleReduce.h. Other boards have enough memory and
// keep the step of their own C library: there this file is empty.
#if defined(ARDUINO_ARCH_ESP8266)
#include "AngleReduce.h"

// The name sinf() and cosf() of the C library call. The linker takes this
// function and leaves the one of the library, with its tables, out.
extern "C" int __ieee754_rem_pio2f(float x, float* rest) {
  return reduceAngle(x, rest);
}
#endif
