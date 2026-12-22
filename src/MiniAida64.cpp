#include "MiniAida64.h"

#if USP_MINI_AIDA64
#include "MiniClient.h"
#include "Net.h"
#include "WebPortal.h"
#include "WifiReserve.h"

namespace uspmini {
namespace {
struct Monitor {
  Monitor(IPAddress ip, uint16_t p) : address(ip), port(p), tcp(ip, p) {}
  IPAddress address;
  uint16_t port;
  Aida64Tcp tcp;
  Aida64Session session;
};
Monitor* monitor = nullptr;
constexpr uint32_t kAdmissionHeap = WifiReserveFreeHeap + 6144;
constexpr uint32_t kConnectBudgetMs = 250;
constexpr uint32_t kReadBudgetMs = 25;
}

void aida64Suspend() {
  delete monitor;
  monitor = nullptr;
}

void aida64Service(bool enabled, IPAddress address, uint16_t port) {
  if (!enabled || !port || !netConnected() || webPortalTakingLargeBody() ||
      (miniClient.alertsEnabled() && miniClient.alertStarved()) ||
      ESP.getFreeHeap() < WifiReserveFreeHeap + 4096) {
    aida64Suspend();
    return;
  }
  if (monitor && (monitor->address != address || monitor->port != port))
    aida64Suspend();
  if (!monitor) {
    if (ESP.getFreeHeap() < kAdmissionHeap ||
        !miniClient.lanStepFits(kConnectBudgetMs)) return;
    monitor = new (std::nothrow) Monitor(address, port);
    if (!monitor) return;
  }
  monitor->session.service(millis(), true, monitor->tcp,
      miniClient.lanStepFits(kConnectBudgetMs),
      miniClient.lanStepFits(kReadBudgetMs));
}

bool aida64Snapshot(Aida64Sample& out) {
  if (!monitor || !monitor->session.fresh(millis())) return false;
  out = monitor->session.sample();
  return true;
}
}
#endif
