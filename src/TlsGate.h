// TlsGate.h — one heap check before every TLS handshake (alerts, weather,
// power schedule).
//
// The closed Wi-Fi SDK allocates while it handles beacons and does not check
// the result: once a handshake leaves it about 1 KB free (200 B largest block)
// it writes through NULL (exc 29, memcpy at 0x4000df64). The old gates looked
// at the total free heap only and left no room for the SDK. A handshake now
// starts only when the total covers its cost plus WifiReserveFreeHeap and the
// largest block can hold its biggest single allocation; otherwise the fetch
// is skipped and retried on its normal backoff.
#pragma once
#include <Arduino.h>
#include "WifiReserve.h"

// Heap one HTTPS fetch takes beyond its receive buffer: the handshake, the
// request, the reply and its parse, with the SDK's own buffers meanwhile.
// Measured on a SmallTV Ultra (smalltv-mod) as free heap before the fetch
// minus the lowest point during it: at most 16,208 B with a 512 B receive
// buffer. That figure less the buffer, rounded up.
#if defined(ARDUINO_ARCH_ESP32)
// ESP32-C2 (mbedTLS, 16 KB receive and 4 KB send buffer). Measured on an
// SDC2 over one hour: free heap before a fetch 68,304 B, lowest point
// 15,788 B, so a fetch takes about 52,500 B. tlsHeapReady() adds the
// fetch's own `rxBuf` on top (about 4 KB or more), so the cost here is the
// measured need less 4 KB, rounded up. The real mbedTLS buffers (16 KB
// receive, 4 KB send) are inside this measured cost; `rxBuf` is only the
// number the fetch asks for, kept so both boards use the same check.
#define TLS_HANDSHAKE_COST 48500u
// The 16 KB receive buffer is the largest single allocation.
#define TLS_LARGEST_BLOCK   17000u
#else
#define TLS_HANDSHAKE_COST 15700u
// The largest single allocation of that fetch, measured on the same run: the
// 6,200 B BearSSL stack thunk, in every fetch. Plus the allocator's header,
// rounded up.
#define TLS_LARGEST_BLOCK   6400u
#endif

// True when a handshake with an `rxBuf`-byte receive buffer fits and still
// leaves WifiReserveFreeHeap (WifiReserve.h), and the largest block holds
// `needBlock` (a host with a heavier handshake asks for more).
// Records what it saw for /api/status.
bool tlsHeapReady(uint32_t rxBuf, uint32_t needBlock = TLS_LARGEST_BLOCK);

// What the last check saw, and how many handshakes it skipped since boot.
// `free` is 0 until the first check.
struct TlsGateStats {
  uint32_t free = 0, block = 0;
  uint16_t skipped = 0;
};
const TlsGateStats& tlsGateStats();

// DIAGNOSTIC BUILD ONLY (issue #131, branch claude/diag-131-skips, not for
// merge): what the gate saw at each of the last few skips, and what the web
// page was doing at that moment.
struct TlsSkip {
  uint32_t ms = 0;        // millis() at the skip
  uint32_t free = 0;      // free heap the gate saw
  uint32_t block = 0;     // largest block the gate saw
  uint16_t webBytes = 0;  // bytes the open web connection had not read yet
  uint8_t webFlags = 0;   // see webPortalState()
};
constexpr uint8_t kTlsSkipSlots = 8;
// The ring and the index of the next slot to write.
const TlsSkip* tlsSkips(uint8_t& next);
// Implemented in WebPortal.cpp: bit 0 an open client, bit 1 a waiting
// connection not yet accepted, bit 2 data waiting on a not yet accepted
// connection, bits 4-5 the server state (0 none, 1 wait read, 2 wait close).
uint8_t webPortalState(uint16_t& unreadBytes);
