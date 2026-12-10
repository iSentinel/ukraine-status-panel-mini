#pragma once
#include <stdint.h>
namespace uspmini {
// Pure bounds calculation. The caller must establish that the SP is from
// the continuation stack, not the TLS or interrupt stack.
inline uint32_t stackHeadroom(uintptr_t low,uintptr_t high,uintptr_t sp) {
  if(!low||high<=low||sp<low||sp>high||(sp&15u))return 0;
  const auto n=sp-low;
  return n>UINT32_MAX?0:uint32_t(n);
}
}
