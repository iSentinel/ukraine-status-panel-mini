#include "MiniAida64.h"

#if USP_MINI_AIDA64
#include "MiniAida64Yield.h"
#include "MiniClient.h"
#include "Net.h"
#include "WebPortal.h"
#include "TlsGate.h"
#include "WifiReserve.h"

namespace uspmini {
namespace {
struct Monitor {
  Monitor(const IPAddress& ip, uint16_t p, const Aida64Retry& earlier)
      : tcp(ip, p), session(earlier) {}
  Aida64Tcp tcp;
  Aida64Session session;
};
// Diagnostic builds only: compiler-sized ELF symbols, no runtime allocation.
#if defined(USP_MINI_AIDA64_SIZE_PROBE)
extern "C" {
__attribute__((used)) const uint8_t aida_size_monitor[sizeof(Monitor)] = {};
__attribute__((used)) const uint8_t aida_size_netclient[sizeof(NetClient)] = {};
__attribute__((used)) const uint8_t aida_size_session[sizeof(Aida64Session)] = {};
__attribute__((used)) const uint8_t aida_size_tcp[sizeof(Aida64Tcp)] = {};
__attribute__((used)) const uint8_t aida_size_fps[sizeof(Aida64FpsHistory)] = {};
}
#endif
Monitor* monitor = nullptr;
Aida64Yield makeWay;
// The wait of a connection that was given up, and the PC it belongs to.
Aida64Retry pastRetry;
uint32_t pastAddress = 0;
uint16_t pastPort = 0;
uint32_t pastFrames = 0, pastRetries = 0, serviceMax = 0, heapMin = UINT32_MAX;
constexpr uint32_t kAdmissionHeap = WifiReserveFreeHeap + 6144;
// What an open connection takes, about: Monitor and the socket of the core.
// The same figure as for MQTT (MiniMqtt.cpp).
constexpr uint32_t kOpenHeap = 1024;
constexpr uint32_t kConnectBudgetMs = 250;
constexpr uint32_t kReadBudgetMs = 25;

/** Forget the wait when the screen is switched off or the PC is another one. */
void followSettings(bool enabled, uint32_t address, uint16_t port) {
  if (enabled && address == pastAddress && port == pastPort) return;
  aida64Suspend();
  pastRetry = {};
  pastAddress = enabled ? address : 0;
  pastPort = port;
}

/** Make the connection's memory, when the wait is over and it fits. */
void openMonitor(const IPAddress& address, uint16_t port) {
  const uint32_t now = millis(), heap = ESP.getFreeHeap();
  const uint32_t need = tlsFreeNeed(miniClient.alertRx()) + kOpenHeap;
  if (pastRetry.leftMs(now) || heap < kAdmissionHeap ||
      !miniClient.lanStepFits(kConnectBudgetMs) ||
      !makeWay.mayOpen(now, miniClient.alertSkip().goodSince, heap, need)) return;
  monitor = new (std::nothrow) Monitor(address, port, pastRetry);
  if (!monitor) {
    pastRetry.since = now;
    if (!pastRetry.delayMs) pastRetry.delayMs = Aida64Session::kRetryMs;
    return;
  }
  makeWay.opened();
  const uint32_t left = ESP.getFreeHeap();
  if (left < heapMin) heapMin = left;
}
}

void aida64Suspend() {
  if (!monitor) return;
  pastFrames += monitor->session.frames();
  pastRetries += monitor->session.retries();
  pastRetry = monitor->session.retryState();
  delete monitor;
  monitor = nullptr;
}

void aida64MakeWay(uint32_t need) {
  if (monitor && ESP.getFreeHeap() < need) monitor->session.pause(monitor->tcp);
}

void aida64Service(bool enabled, const IPAddress& address, uint16_t port) {
  const bool starved = miniClient.alertsEnabled() && miniClient.alertStarved();
  if (starved && monitor) makeWay.yielded(millis());
  followSettings(enabled && port, uint32_t(address), port);
  if (!enabled || !port || !netConnected() || webPortalTakingLargeBody() || starved) {
    aida64Suspend();
    return;
  }
  if (monitor && ESP.getFreeHeap() < WifiReserveFreeHeap + 4096) {
    aida64Suspend();
    return;
  }
  if (!monitor) openMonitor(address, port);
  if (!monitor) return;
  const uint32_t start = millis();
  const auto link = monitor->session.link();
  if (link == Aida64Link::Waiting && monitor->session.retryInMs(start)) return;
  const bool needsConnect = link == Aida64Link::Off || link == Aida64Link::Waiting;
  monitor->session.service(start, true, monitor->tcp,
      !needsConnect || miniClient.lanStepFits(kConnectBudgetMs),
      miniClient.lanStepFits(kReadBudgetMs));
  const uint32_t elapsed = millis() - start;
  if (elapsed > serviceMax) serviceMax = elapsed;
  const uint32_t heap = ESP.getFreeHeap();
  if (heap < heapMin) heapMin = heap;
}

Aida64Diagnostics aida64Diagnostics() {
  const uint32_t now = millis();
  return {pastFrames + (monitor ? monitor->session.frames() : 0),
          pastRetries + (monitor ? monitor->session.retries() : 0),
          monitor ? monitor->session.ageMs(now) : UINT32_MAX,
          serviceMax, heapMin,
          monitor ? monitor->session.retryInMs(now) : pastRetry.leftMs(now),
          monitor ? monitor->session.problem() : pastRetry.problem,
          monitor && monitor->session.link() == Aida64Link::Streaming};
}

bool aida64Fresh() {
  return monitor && monitor->session.fresh(millis());
}

const Aida64FpsHistory* aida64FpsHistory() {
  return aida64Fresh() ? &monitor->session.fps() : nullptr;
}

bool aida64Snapshot(Aida64Sample& out) {
  if (!aida64Fresh()) return false;
  out = monitor->session.sample();
  return true;
}
}
#endif
