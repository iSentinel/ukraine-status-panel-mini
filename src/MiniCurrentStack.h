#pragma once
#include "MiniPowerStackProbe.h"
#include <cont.h>
namespace uspmini {
inline __attribute__((noinline)) uint32_t currentStack() {
  uintptr_t sp;
  asm volatile("mov %0, a1" : "=a"(sp));
  const auto* c=g_pcont;
  if(!c)return 0;
  const uintptr_t low=reinterpret_cast<uintptr_t>(c->stack);
  const uintptr_t high=low+sizeof(c->stack);
  if(reinterpret_cast<uintptr_t>(c->stack_end)!=high)return 0;
  return stackHeadroom(low,high,sp);
}
}
