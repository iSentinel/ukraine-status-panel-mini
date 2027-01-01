// ShortPackets.h - asks servers for shorter packets (issue 431). ESP8266
// panel only.
//
// A wireless keyboard near the panel can send a short radio pulse every few
// milliseconds. One was measured: a pulse every 4.4 ms. After a few losses the
// router goes down to its slowest speed, where a usual packet of 576 bytes
// takes about 5 ms on the air: every try meets a pulse. A packet of 400 bytes
// takes under 4 ms and can pass between two pulses.
//
// A server learns the largest packet when the panel connects to it. The
// network library takes that number from the connection to the router, so it
// is enough to set it there. The panel then also sends shorter packets itself.
#pragma once
#include <cstdint>

namespace uspmini {

// Largest packet in bytes: 360 of data and 40 of addresses. Without this the
// library asks for 536 of data.
constexpr uint16_t kPacketBytes = 400;

// Sets the size on the connection to the router only: `station` is its
// number. The panel's own setup network in the same list stays as it was.
template <typename Link>
void askForShortPackets(Link* first, int station) {
  for (Link* link = first; link; link = link->next)
    if (link->num == station) link->mtu = kPacketBytes;
}

}  // namespace uspmini
