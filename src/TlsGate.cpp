#include "TlsGate.h"
#include "Platform.h"

static TlsGateStats g_stats;
static TlsSkip g_skips[kTlsSkipSlots];
static uint8_t g_nextSkip = 0;

// Diagnostic: keep what this skip saw (TlsGate.h, issue #131).
static void recordSkip() {
  TlsSkip& slot = g_skips[g_nextSkip];
  slot.ms = millis();
  slot.free = g_stats.free;
  slot.block = g_stats.block;
  slot.webFlags = webPortalState(slot.webBytes);
  g_nextSkip = (g_nextSkip + 1) % kTlsSkipSlots;
}

const TlsSkip* tlsSkips(uint8_t& next) {
  next = g_nextSkip;
  return g_skips;
}

bool tlsHeapReady(uint32_t rxBuf, uint32_t needBlock) {
  const uint32_t needFree = rxBuf + TLS_HANDSHAKE_COST + WifiReserveFreeHeap;
  g_stats.free = ESP.getFreeHeap();
  g_stats.block = platformMaxFreeBlock();
  if (g_stats.free >= needFree && g_stats.block >= needBlock) return true;
  if (g_stats.skipped < 0xFFFF) g_stats.skipped++;
  recordSkip();
  return false;
}

const TlsGateStats& tlsGateStats() { return g_stats; }
