#pragma once
#include "MiniSettingsIntegrity.h"
#include <type_traits>
namespace uspmini {
// Caller holds the exclusive Settings/WebSettings lease and has already
// authorized the reset. No removal of the active configuration is needed.
template<class S,class Persist> bool factoryResetAtomically(S& live,Persist persist){
#if !defined(ARDUINO_ARCH_ESP32)
  // The ESP32 core's String move is not marked noexcept, although it only
  // hands over the buffer and never allocates; so the check is ESP8266 only.
  static_assert(std::is_nothrow_move_assignable<S>::value,"reset commit must move");
#endif
  // Keep the replacement off the constrained ESP8266 continuation stack.
  // Allocation failure leaves both live settings and persistent storage intact.
  std::unique_ptr<S> next(new (std::nothrow) S{});
  if(!next)return false;
  next->setDefaults();
  if(!settingsUsable(*next)||!persist(*next))return false;
  live=std::move(*next);
  return true;
}
}
