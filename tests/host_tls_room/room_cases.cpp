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
const char kOtherRoots[] = "any other list";

// The parts of FetchRequest and TlsRoots that admitTls() uses.
struct FetchRequest {
  const char* trust;
  uint16_t rx;
  TlsGateReceipt* admission;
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

struct Outcome {
  bool started;
  TlsAdmission seen;
};
Outcome request(const char* trust, uint32_t takes, uint32_t heap) {
  freeHeap = heap;
  listTakes = takes;
  Outcome out{};
  TlsRoots roots;
  const char* error = "";
  out.started = admitTls(FetchRequest{trust, 4096, &out.seen}, roots, error);
  assert(out.started == !*error);
  return out;
}

// The skipped alert check of 24 December: 28,720 B were free.
void testSkippedCheckStartsNow() {
  assert(request(kAlertGoogleRoots, kShortTakes, 28720).started);
  const Outcome other = request(kOtherRoots, kFullTakes, 28720);
  assert(!other.started && other.seen.stage == TlsAdmissionStage::PreTrust);
}

// The exact limits before the certificates are loaded.
void testLimitsBefore() {
  assert(request(kAlertGoogleRoots, kShortTakes, 27092).started);
  assert(!request(kAlertGoogleRoots, kShortTakes, 27091).started);
  assert(request(kOtherRoots, kFullTakes, 29012).started);
  assert(!request(kOtherRoots, kFullTakes, 29011).started);
}

// After loading, an alert check needs 26,452 B and every other list
// 26,964 B: a list that takes more than expected is stopped here.
void testLimitsAfter() {
  const struct { const char* trust; uint32_t need; } cases[] = {
      {kAlertGoogleRoots, 26452}, {kOtherRoots, 26964}};
  for (const auto& c : cases) {
    assert(request(c.trust, 29012 - c.need, 29012).started);
    const Outcome out = request(c.trust, 29012 - c.need + 1, 29012);
    assert(!out.started && out.seen.stage == TlsAdmissionStage::PostTrust);
    assert(out.seen.postNeed == c.need);
  }
}

// The alert checks lost while the weather and the fuel prices did not answer
// (Ultra, 27 December): free memory after the certificates were loaded.
void testLostChecksStartNow() {
  for (const uint32_t after : {26464u, 26704u, 26912u})
    assert(request(kAlertGoogleRoots, kShortTakes, after + kShortTakes).started);
}
}  // namespace
}  // namespace uspmini

int main() {
  using namespace uspmini;
  testSkippedCheckStartsNow();
  testLimitsBefore();
  testLimitsAfter();
  testLostChecksStartNow();
  std::puts("PASS: memory before a secure connection: an alert check asks "
            "for less than the others");
}
