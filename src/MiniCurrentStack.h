#pragma once
// currentStack(): free bytes left on the main loop's stack right now. The
// power schedule and the update check start only with enough left.
#include "MiniPowerStackProbe.h"
#if defined(ARDUINO_ARCH_ESP32)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_cpu.h>
namespace uspmini {
// ESP32: the loop runs in its own task; the free part of its stack is the
// distance from the stack pointer down to the start of the task's stack.
inline __attribute__((noinline)) uint32_t currentStack() {
  const uintptr_t low=reinterpret_cast<uintptr_t>(pxTaskGetStackStart(nullptr));
  const uintptr_t sp=reinterpret_cast<uintptr_t>(esp_cpu_get_sp());
  return (low&&sp>low)?uint32_t(sp-low):0;
}
}
#else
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
#endif
