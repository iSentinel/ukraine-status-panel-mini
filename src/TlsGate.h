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

// Room that must still be left when the trusted certificates are loaded.
constexpr uint32_t kTlsTrustMargin = 2048;
// Heap set aside for the certificates before they are loaded: this room and
// 2 KB for a list (the three certificates of the full alert list take
// 1,936 B on the Ultra).
constexpr uint32_t kTlsTrustHeap = kTlsTrustMargin + 2048;
// The same for the short alert list (kAlertGoogleRoots), which takes 632 B.
constexpr uint32_t kTlsShortTrustHeap = kTlsTrustMargin + 768;
// The same two for the alert check itself with the short list
// (FetchRequest::alertPoll). It leaves 512 B less room than all other
// requests (issue #307): it goes first when memory is short. This is room on
// top of the cost of the handshake and of the Wi-Fi reserve, which stay the
// same.
constexpr uint32_t kTlsPollTrustMargin = kTlsTrustMargin - 512;
constexpr uint32_t kTlsPollTrustHeap = kTlsPollTrustMargin + 640;
// Which of the three a request sets aside. `shortList`: it loads the short
// alert list. `alertPoll`: it is the alert check itself.
constexpr uint32_t tlsTrustHeap(bool shortList, bool alertPoll) {
  return !shortList ? kTlsTrustHeap : alertPoll ? kTlsPollTrustHeap : kTlsShortTrustHeap;
}
// What a download with an `rx`-byte receive buffer asks for before it
// loads the trusted certificates (admitTls(), MiniClient.cpp): free memory
// in all, and in one piece.
constexpr uint32_t tlsFreeNeed(uint32_t rx, uint32_t trustHeap = kTlsTrustHeap) {
  return rx + trustHeap + TLS_HANDSHAKE_COST + WifiReserveFreeHeap;
}
constexpr uint32_t tlsBlockNeed(uint32_t rx) {
  return rx + 1024 > TLS_LARGEST_BLOCK ? rx + 1024 : TLS_LARGEST_BLOCK;
}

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
