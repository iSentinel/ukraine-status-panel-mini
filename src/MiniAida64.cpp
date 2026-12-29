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
  Monitor(const IPAddress& ip, uint16_t p) : tcp(ip, p) {}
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
uint32_t pastFrames = 0, pastRetries = 0, serviceMax = 0, heapMin = UINT32_MAX;
constexpr uint32_t kAdmissionHeap = WifiReserveFreeHeap + 6144;
// What an open connection takes, about: Monitor and the socket of the core.
// The same figure as for MQTT (MiniMqtt.cpp).
constexpr uint32_t kOpenHeap = 1024;
constexpr uint32_t kConnectBudgetMs = 250;
constexpr uint32_t kReadBudgetMs = 25;
}

void aida64Suspend() {
  if (!monitor) return;
  pastFrames += monitor->session.frames();
  pastRetries += monitor->session.retries();
  delete monitor;
  monitor = nullptr;
}

void aida64MakeWay(uint32_t need) {
  if (monitor && ESP.getFreeHeap() < need) monitor->session.pause(monitor->tcp);
}

void aida64Service(bool enabled, const IPAddress& address, uint16_t port) {
  const bool starved = miniClient.alertsEnabled() && miniClient.alertStarved();
  if (starved && monitor) makeWay.yielded(millis());
  if (!enabled || !port || !netConnected() || webPortalTakingLargeBody() || starved) {
    aida64Suspend();
    return;
  }
  if (monitor && ESP.getFreeHeap() < WifiReserveFreeHeap + 4096) {
    aida64Suspend();
    return;
  }
  if (monitor && !monitor->tcp.matches(address, port))
    aida64Suspend();
  if (!monitor) {
    const uint32_t need = tlsFreeNeed(miniClient.alertRx()) + kOpenHeap;
    if (ESP.getFreeHeap() < kAdmissionHeap ||
        !makeWay.mayOpen(millis(), miniClient.alertSkip().goodSince, ESP.getFreeHeap(), need) ||
        !miniClient.lanStepFits(kConnectBudgetMs)) return;
    monitor = new (std::nothrow) Monitor(address, port);
    if (!monitor) return;
    const uint32_t heap = ESP.getFreeHeap();
    if (heap < heapMin) heapMin = heap;
  }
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
  const uint32_t now = monitor ? millis() : 0;
  return {pastFrames + (monitor ? monitor->session.frames() : 0),
          pastRetries + (monitor ? monitor->session.retries() : 0),
          monitor ? monitor->session.ageMs(now) : UINT32_MAX,
          serviceMax, heapMin,
          monitor ? monitor->session.retryInMs(now) : 0,
          monitor ? monitor->session.problem() : Aida64Problem::None,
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
