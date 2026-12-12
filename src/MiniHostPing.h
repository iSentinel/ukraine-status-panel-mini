#pragma once
// Ping of one device in the home network (ICMP echo), for SvitloBot in
// Host mode (MiniSvitlobot.h): the device answers while it has mains power.
//
// The ping runs in the background: hostPingStart() returns at once, and
// hostPingTake() is asked in the main loop until the answer is known. So a
// device that does not answer never holds the panel. One check sends up to
// two echo requests one second apart; one answer is enough.
//
// ESP8266: the ping of the Espressif SDK (ping.h). ESP32: the ping of
// ESP-IDF (ping/ping_sock.h), which runs as a short task of its own.
#include <stdint.h>

namespace uspmini {

/** State of the ping check. */
enum class PingResult : uint8_t {
  Idle,      // no check was started (or its result was already taken)
  Running,   // the check is not finished yet
  Reply,     // the device answered
  NoReply,   // no answer
};

/**
 * Start one check of `host` (a dotted IPv4 address such as "192.168.1.20").
 * @return false when the address is wrong, a check still runs, or the ping
 *         could not start
 */
bool hostPingStart(const char* host);

/**
 * The state of the last check. A finished result (Reply or NoReply) is given
 * once; after that the state is Idle again and a new check can start.
 */
PingResult hostPingTake();

}  // namespace uspmini
