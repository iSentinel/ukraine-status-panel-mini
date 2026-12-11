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
// ESP32-C2 (mbedTLS): not measured yet. mbedTLS keeps a 16 KB receive and a
// 4 KB send buffer, plus the certificate check and the HTTP client, so the
// gate starts from a safe estimate. Check "tls" in /api/status on a panel
// and lower these only with measured figures.
#define TLS_HANDSHAKE_COST 36000u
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
