// KeepAliveGuard.h - the panel goes on working when the Wi-Fi library has
// no free buffer for a keep-alive message (issue 333). ESP8266 panel only.
//
// The Wi-Fi library regularly sends the router a short empty message, so
// that the router does not forget the panel. For such messages the library
// has 8 small buffers. When all 8 are in use, for example because the
// router does not confirm what it gets, the library stops on purpose in an
// endless loop, and the watchdog restarts the panel.
//
// With this guard the library then gets a spare message that is never sent.
// It takes no heap memory and waits for nothing. One missing keep-alive
// message does no harm: the next one follows by itself, and the router also
// sees the panel's usual traffic.
#pragma once
#include <stdint.h>

namespace keepalive {

// How many keep-alive messages were left out since the panel started.
uint32_t skipped();

}  // namespace keepalive
