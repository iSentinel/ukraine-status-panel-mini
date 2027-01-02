// Host test of the two memory checks before a secure connection.
// tests/test_tls_room.py cuts the real admitTls() out of src/MiniClient.cpp
// into room_code.inc and builds it together with the stand-ins below.
#include <Arduino.h>

#include <cassert>
#include <cstdio>

#include "MiniTlsAdmission.h"
#include "TlsGate.h"

// The memory of the panel, as the two checks see it.
static uint32_t freeHeap = 0;
static uint32_t listTakes = 0;       // what loading the certificates takes
constexpr uint32_t kBlock = 20000;   // the largest piece is never short here
static TlsGateStats stats;

const TlsGateStats& tlsGateStats() { return stats; }
bool tlsHeapReady(uint32_t rxBuf, uint32_t needBlock) {
  stats.free = freeHeap;
  stats.block = kBlock;
  return freeHeap >= rxBuf + TLS_HANDSHAKE_COST + WifiReserveFreeHeap &&
         kBlock >= needBlock;
}

namespace uspmini {
namespace {
struct FakeEsp {
  uint32_t getFreeHeap() const { return freeHeap; }
} fakeEsp;
uint32_t platformMaxFreeBlock() { return kBlock; }

const char kAlertGoogleRoots[] = "short list";
const char kWeatherX1[] = "one certificate";
const char kGoogleRsaRoot[] = "one RSA certificate";
const char kOtherRoots[] = "any other list";

// The parts of FetchRequest and TlsRoots that admitTls() uses.
struct FetchRequest {
  const char* trust;
  uint16_t rx;
  TlsGateReceipt* admission;
  bool alertPoll;
};
struct TlsRoots {
  size_t load(const char*) {
    freeHeap -= listTakes;
    return 2;
  }
};

#define ARDUINO_ARCH_ESP8266 1
#define ESP fakeEsp
#include "room_code.inc"
#undef ESP
#undef ARDUINO_ARCH_ESP8266

// What the lists take on the Ultra.
constexpr uint32_t kShortTakes = 632, kFullTakes = 1936;

// Who asks: the alert check itself, the target list or the alert map with
// the same short list, and any request with another list.
struct Role {
  const char* trust;
  bool alertPoll;
  uint32_t takes;    // what its list takes
  uint32_t before;   // free memory it needs before the list is loaded
  uint32_t after;    // and after that
};
constexpr Role kPoll{kAlertGoogleRoots, true, kShortTakes, 27092, 26452};
constexpr Role kOptional{kAlertGoogleRoots, false, kShortTakes, 27732, 26964};
constexpr Role kOther{kOtherRoots, false, kFullTakes, 29012, 26964};
// The alert check after a change of the server's certificates.
constexpr Role kPollFull{kOtherRoots, true, kFullTakes, 29012, 26964};

// The alert check of siren.pp.ua, and the weather with the same list.
constexpr Role kPollSiren{kWeatherX1, true, kShortTakes, 27092, 26452};
constexpr Role kWeather{kWeatherX1, false, kShortTakes, 29012, 26964};
// The alert check of Kyiv Digital, and the report of alerts.in.ua likewise.
constexpr Role kPollKyiv{kGoogleRsaRoot, true, kShortTakes, 27092, 26452};
constexpr Role kReport{kGoogleRsaRoot, false, kShortTakes, 29012, 26964};

struct Outcome {
  bool started;
  TlsAdmission seen;
};
Outcome request(const Role& role, uint32_t takes, uint32_t heap) {
  freeHeap = heap;
  listTakes = takes;
  Outcome out{};
  TlsRoots roots;
  const char* error = "";
  out.started = admitTls(FetchRequest{role.trust, 4096, &out.seen, role.alertPoll},
                         roots, error);
  assert(out.started == !*error);
  return out;
}

// The skipped alert check of 24 December: 28,720 B were free.
void testSkippedCheckStartsNow() {
  assert(request(kPoll, kPoll.takes, 28720).started);
  const Outcome other = request(kOther, kOther.takes, 28720);
  assert(!other.started && other.seen.stage == TlsAdmissionStage::PreTrust);
}

// Both exact limits of every role, and one byte below each.
void testLimits(const Role& role) {
  assert(request(role, role.takes, role.before).started);
  const Outcome early = request(role, role.takes, role.before - 1);
  assert(!early.started && early.seen.stage == TlsAdmissionStage::PreTrust);
  assert(early.seen.preNeed == role.before);

  // A list that takes more than expected is stopped after loading.
  constexpr uint32_t kHeap = 29012;
  assert(request(role, kHeap - role.after, kHeap).started);
  const Outcome late = request(role, kHeap - role.after + 1, kHeap);
  assert(!late.started && late.seen.stage == TlsAdmissionStage::PostTrust);
  assert(late.seen.postNeed == role.after);
}

// The alert checks lost while the weather and the fuel prices did not answer
// (Ultra, 27 December): free memory after the certificates were loaded.
void testLostChecksStartNow() {
  for (const uint32_t after : {26464u, 26704u, 26912u}) {
    assert(request(kPoll, kPoll.takes, after + kPoll.takes).started);
    assert(!request(kOptional, kOptional.takes, after + kOptional.takes).started);
  }
}
}  // namespace
}  // namespace uspmini

int main() {
  using namespace uspmini;
  testSkippedCheckStartsNow();
  for (const Role& role : {kPoll, kOptional, kOther, kPollFull, kPollSiren, kWeather,
                           kPollKyiv, kReport}) testLimits(role);
  testLostChecksStartNow();
  std::puts("PASS: memory before a secure connection: only the alert check "
            "itself asks for less");
}
