// ShortPackets.h - asks servers for shorter packets (issue 431). ESP8266
// panel only.
//
// A wireless keyboard near the panel can send a short radio pulse every few
// milliseconds. One was measured: a pulse every 4.4 ms. After a few losses the
// router goes down to its slowest speed, where a usual packet of 576 bytes
// takes about 5 ms on the air: every try meets a pulse. A packet of 400 bytes
// takes under 4 ms and can pass between two pulses.
//
// A server learns the largest piece of data when the panel connects to it.
// --wrap in platformio.ini sends the question of the network library about
// this size to ShortPackets.cpp. The panel then also sends shorter pieces.
//
// The packet size of the whole Wi-Fi connection (mtu) must stay as it is: the
// library does not ask the router for an address if it is under 576 bytes.
#pragma once
#include <cstdint>

namespace uspmini {

// Largest piece of data in bytes; 40 bytes of addresses come on top. The
// library would take 536.
constexpr uint16_t kPieceBytes = 360;

// The size to use where the library would take `usual`; never a larger one.
constexpr uint16_t shortPiece(uint16_t usual) {
  return usual < kPieceBytes ? usual : kPieceBytes;
}

}  // namespace uspmini
