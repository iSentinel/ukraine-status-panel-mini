// TlsPause.h - lets the Wi-Fi library work while the panel calculates the
// keys of a secure connection (issue 431). ESP8266 panel only.
//
// A new secure connection takes long calculations. The TLS library of the
// core runs each of them without a pause, up to 0.9 s on the Ultra. The
// Wi-Fi library gets no turn in that time: its buffers fill up and the panel
// stops answering the router. The router then repeats every message, believes
// that the link is bad and may go down to its slowest speed, where long
// messages are lost more easily.
//
// The calculations call the small copy function br_ccopy() in their loops.
// --wrap in platformio.ini sends these calls to TlsPause.cpp, which gives the
// Wi-Fi library a turn every few milliseconds. The loop of Curve25519 does
// not call it, so the panel no longer offers this curve to servers: they
// then take P-256, which every server of the panel knows.
#pragma once
#include <bearssl/bearssl_ssl.h>

namespace tlspause {

// In the loops above, the Wi-Fi library gets a turn if it had none for this
// long, in microseconds. Other parts of the calculations can take longer: the
// longest gap measured was 71 ms.
constexpr uint32_t kEveryUs = 5000;

// Call before the handshake begins: offers only the curves that can pause.
void chooseCurves(br_ssl_engine_context& engine);

}  // namespace tlspause
