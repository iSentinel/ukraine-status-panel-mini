// MiniAlertRelay.cpp — the TCP connection to the owner's alert relay (see
// MiniAlertRelay.h).
#include "MiniAlertRelay.h"

#if USP_MINI_ALERT_RELAY
#include <Arduino.h>
#include <new>
#include <time.h>
#include "Clock.h"
#include "DigestAuth.h"
#include "MiniClient.h"
#include "MiniRelaySettings.h"
#include "Net.h"
#include "Platform.h"
#include "Sha256Stream.h"
#include "WebPortal.h"
#include "WifiReserve.h"

namespace uspmini {
namespace {
static_assert(kRelayKeyLen == digestauth::kKeyLen, "the key is used as it is");

// A connection attempt gives up after this time ...
constexpr uint32_t kOpenMs = 100;
// ... and is made only when so much is left before the next alert check.
constexpr uint32_t kOpenWorstMs = 250;
// Free memory needed to connect, and below which the connection is closed:
// the direct alert checks come first.
constexpr uint32_t kOpenHeap = WifiReserveFreeHeap + 6144;
constexpr uint32_t kDropHeap = WifiReserveFreeHeap + 4096;

/** The TCP connection. The client object exists only while it is open. */
class PanelPort final : public RelayPort {
 public:
  explicit PanelPort(const RelaySettings& settings) : settings_(settings) {}

  bool open(const RelayRequest& request) override {
    IPAddress address;
    if (!address.fromString(settings_.host)) return false;
    client_ = new (std::nothrow) NetClient();
    if (!client_) return false;
#if defined(ARDUINO_ARCH_ESP32)
    const bool ok = client_->connect(address, settings_.port, int32_t(kOpenMs));
#else
    client_->setTimeout(kOpenMs);
    const bool ok = client_->connect(address, settings_.port);
#endif
    // At most 55 bytes on a new connection: they fit into its send buffer.
    return ok && client_->write(request.bytes, request.size) == request.size;
  }

  size_t read(uint8_t* out, size_t capacity) override {
    const int there = client_ ? client_->available() : 0;
    if (there <= 0) return 0;
    const int got = client_->read(out, size_t(there) < capacity ? size_t(there) : capacity);
    return got > 0 ? size_t(got) : 0;
  }

  bool connected() override { return client_ && client_->connected(); }

  // abort() drops the connection at once, without the wait of stop().
  void close() override {
    if (!client_) return;
#if defined(ARDUINO_ARCH_ESP32)
    client_->stop();
#else
    client_->abort();
#endif
    delete client_;
    client_ = nullptr;
  }

  void sign(const uint8_t* data, size_t size, uint8_t out[kRelayTagLen]) override {
    Sha256Stream sha;
    digestauth::hmac16Sha256(sha, reinterpret_cast<const uint8_t*>(settings_.key),
                             data, size, out);
  }

 private:
  const RelaySettings& settings_;
  static NetClient* client_;   // outlives the port, which is made for every step
};
NetClient* PanelPort::client_ = nullptr;

// Made only while the relay is switched on: a panel without one spends no
// memory on it.
RelaySession* session = nullptr;
uint16_t settingsUsed = 0;   // the settings the connection was made with

/** Close the connection and forget what the relay said. */
void drop(RelayPort& port) {
  if (!session) return;
  session->stop(port);
  delete session;
  session = nullptr;
  miniClient.forgetRelay();
}

bool complete(const RelaySettings& settings) {
  return settings.host[0] && relayValidKey(settings.key);
}
}  // namespace

void relayService(const RelaySettings& settings) {
  PanelPort port(settings);
  if (!settings.enabled || !complete(settings) || !miniClient.alertsEnabled() ||
      settings.revision != settingsUsed) {
    drop(port);
    settingsUsed = settings.revision;
    return;
  }
  if (!session) session = new (std::nothrow) RelaySession;
  if (!session) return;
  const uint32_t now = millis();
  const uint32_t heap = ESP.getFreeHeap();
  if (session->link() == RelayLink::Online) {
    // The direct alert checks need the memory more.
    if (heap < kDropHeap || miniClient.alertStarved())
      session->fail(now, RelayProblem::Memory, port);
    else if (!netConnected())
      session->fail(now, RelayProblem::Connect, port);
  }
  if (!netConnected() || !clockSynced()) return;
  const bool fits = heap >= kOpenHeap && !miniClient.alertStarved() &&
                    !webPortalTakingLargeBody() && miniClient.lanStepFits(kOpenWorstMs);
  const RelayRequest request(miniClient.alertRegion(), miniClient.alertDistrict());
  RegionalEvidence level;
  if (session->service(now, uint32_t(time(nullptr)), fits, request, port, level))
    miniClient.noteRelay(level);
}

bool relayOnline() { return session && session->link() == RelayLink::Online; }
uint32_t relayFrames() { return session ? session->frames() : 0; }
RelayProblem relayProblem(const RelaySettings& settings) {
  if (!complete(settings)) return RelayProblem::Setup;
  return session ? session->problem() : RelayProblem::None;
}
}  // namespace uspmini
#endif  // USP_MINI_ALERT_RELAY
