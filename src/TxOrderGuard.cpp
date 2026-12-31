// TxOrderGuard.cpp - connects TxOrder.h to the closed Wi-Fi library. The
// ESP32 builds compile this file to nothing.
#if defined(ARDUINO_ARCH_ESP8266)
#ifndef IRAM_ATTR   // the host test brings its own
#include <Arduino.h>
#endif
#include "TxOrder.h"

// The library has no public description. The layout below was read from the
// machine code of exactly this version, so another one must not build.
#if !defined(NONOSDK22x_190703)
#error "TxOrderGuard.cpp knows only the Wi-Fi library NONOSDK22x_190703"
#endif

// The part of the library that sends. Its state begins 4 bytes before this
// variable.
extern "C" const volatile uint32_t lmacConfMib[];

// --wrap in platformio.ini sends the calls of the interrupt handler of the
// library (wDev_ProcessFiq) here; __real_<name> is the original.
extern "C" {
void __real_lmacProcessRtsStart(uint32_t queue);
void __real_lmacProcessTXStartData(uint32_t queue);
void __real_lmacProcessTxSuccess(uint32_t queue, uint32_t signal);
void __real_lmacProcessTxRtsError(uint32_t reason, uint32_t queue);
void __real_lmacProcessCtsTimeout(uint32_t queue);
void __real_lmacProcessTxError(uint32_t reason);
void __real_lmacProcessAckTimeout();
}

namespace {

#define RADIO_CODE __attribute__((always_inline)) inline

struct Library {
  static constexpr uint8_t kQueues = 8;
  static constexpr uint8_t kAsked = 1;   // state: waits for the router's answer

  RADIO_CODE const volatile uint32_t* words() const { return lmacConfMib - 1; }
  RADIO_CODE const volatile uint8_t* state() const {
    return reinterpret_cast<const volatile uint8_t*>(words());
  }
  RADIO_CODE uint8_t active() const { return state()[0]; }
  RADIO_CODE bool frameOnAir() const { return words()[10] != 0; }
  RADIO_CODE bool waitsForAnswer(uint8_t queue) const {
    return queue < kQueues && state()[48 + 36 * queue + 17] == kAsked;
  }
  RADIO_CODE void answerStart(uint8_t queue) { __real_lmacProcessRtsStart(queue); }
  RADIO_CODE void dataStart(uint8_t queue) { __real_lmacProcessTXStartData(queue); }
  RADIO_CODE void notConfirmed() { __real_lmacProcessAckTimeout(); }
};

Library g_library;
txorder::Order<Library> g_order;   // touched only by the Wi-Fi interrupt

}  // namespace

uint32_t txorder::reordered() { return g_order.reordered(); }
uint32_t txorder::lostEnds() { return g_order.lostEnds(); }

// The interrupt handler keeps all reports that wait in the register a12. The
// two entries below hand it over as the second argument. A computer (host
// test) has no such register.
#if defined(__XTENSA__)
asm(R"(
  .section .iram.text.txorder, "ax"
  .align 4
  .global __wrap_lmacProcessRtsStart
  .type __wrap_lmacProcessRtsStart, @function
__wrap_lmacProcessRtsStart:
  mov.n a3, a12
  j usp_tx_answer_start
  .align 4
  .global __wrap_lmacProcessTXStartData
  .type __wrap_lmacProcessTXStartData, @function
__wrap_lmacProcessTXStartData:
  mov.n a3, a12
  j usp_tx_data_start
  .text
)");
#endif

extern "C" {

IRAM_ATTR __attribute__((used)) void usp_tx_answer_start(uint32_t queue, uint32_t reports) {
  g_order.answerStart(g_library, reports, queue);
}

IRAM_ATTR __attribute__((used)) void usp_tx_data_start(uint32_t queue, uint32_t reports) {
  g_order.dataStart(g_library, reports, queue);
}

// The rest of the work after each kind of end. One copy for all of them.
static IRAM_ATTR __attribute__((noinline)) void ended() { g_order.ended(g_library); }

IRAM_ATTR void __wrap_lmacProcessTxSuccess(uint32_t queue, uint32_t signal) {
  __real_lmacProcessTxSuccess(g_order.endedQueue(g_library, queue), signal);
  ended();
}

IRAM_ATTR void __wrap_lmacProcessTxRtsError(uint32_t reason, uint32_t queue) {
  __real_lmacProcessTxRtsError(reason, g_order.endedQueue(g_library, queue));
  ended();
}

IRAM_ATTR void __wrap_lmacProcessCtsTimeout(uint32_t queue) {
  __real_lmacProcessCtsTimeout(g_order.endedQueue(g_library, queue));
  ended();
}

IRAM_ATTR void __wrap_lmacProcessTxError(uint32_t reason) {
  __real_lmacProcessTxError(reason);
  ended();
}

IRAM_ATTR void __wrap_lmacProcessAckTimeout() {
  __real_lmacProcessAckTimeout();
  ended();
}

}  // extern "C"

#endif  // ARDUINO_ARCH_ESP8266
