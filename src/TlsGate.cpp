#include "TlsGate.h"
#include "Platform.h"

static TlsGateStats g_stats;

bool tlsHeapReady(uint32_t rxBuf, uint32_t needBlock) {
  const uint32_t needFree = rxBuf + TLS_HANDSHAKE_COST + WifiReserveFreeHeap;
  g_stats.free = ESP.getFreeHeap();
  g_stats.block = platformMaxFreeBlock();
  if (g_stats.free >= needFree && g_stats.block >= needBlock) return true;
  if (g_stats.skipped < 0xFFFF) g_stats.skipped++;
  return false;
}

const TlsGateStats& tlsGateStats() { return g_stats; }
