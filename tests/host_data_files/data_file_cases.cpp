// Host test of the requests for the project's own data files: the two fuel
// files and the sports calendar. tests/test_data_file_requests.py cuts the
// real functions out of src/MiniClient.cpp into data_file_code.inc and
// builds them together with the stand-in for fetch() below. The stand-in
// notes the certificate list of each request and gives the next answer.
#include <Arduino.h>

#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include <ArduinoJson.h>

#include "MiniFlashText.h"
#include "MiniPollPolicy.h"
#include "MiniPowerBudget.h"
#include "MiniWeatherTrust.h"
#define private public   // the test looks at the state of each source
#include "MiniClient.h"
#undef private

namespace uspmini {
namespace {

// Stand-ins for the certificate lists: only the choice is looked at here.
const char kWeatherRoots[] = "full list";
const char kWeatherX1[] = "X1";

// The parts of FetchRequest and FetchReport that these requests use.
struct FetchRequest {
  const char* url;
  const char* trust;
  uint16_t rx;
  void* session;
  uint16_t handshakeMs = 0;
  uint16_t httpMs = 0;
  uint32_t maxAgeSec = 0;
};
struct FetchReport {
  FetchDiag& diag;
  const char*& error;
  bool& tooLarge;
};

// What the next request gives: HTTP code, TLS error, reason ("" is good).
struct Answer {
  int status;
  int tls;
  const char* error;
};
const Answer kUntrusted{-1, kWeatherUntrustedChain, "TLS chain"};
const Answer kNoMemory{0, 0, "TLS heap after trust"};
const Answer kNoFile{404, 0, "HTTP status"};

Answer answer;
std::string usedTrust;   // the certificate list of the last request

bool fetch(const FetchRequest& rq, JsonDocument&, const FetchReport& out) {
  usedTrust = rq.trust ? rq.trust : "none";
  out.diag.status = answer.status;
  out.diag.tls = answer.tls;
  out.error = answer.error;
  return !*answer.error;
}

#include "data_file_code.inc"

const std::string kX1 = kWeatherX1;
const std::string kFull = kWeatherRoots;

enum Source { kChains, kAverage, kSports, kF1Tables, kFootball, kSources };

// One request of `source` with the given answer. Returns the certificate
// list that the request used.
std::string ask(MiniClient& client, int source, const Answer& next) {
  answer = next;
  usedTrust.clear();
  if (source >= kSports) client.serviceSports(source - kSports);
  else client.serviceFuel(source);
  return usedTrust;
}

// X1 first; after a chain X1 cannot check one request with the full list,
// whatever that request gives; then X1 again. The others keep X1.
void testOneFullListRequest(int source, const Answer& second) {
  MiniClient client;
  assert(ask(client, source, kNoFile) == kX1);
  assert(ask(client, source, kNoMemory) == kX1);
  assert(ask(client, source, kUntrusted) == kX1);
  for (int other = 0; other < kSources; ++other)
    if (other != source) assert(ask(client, other, kNoFile) == kX1);
  assert(ask(client, source, second) == kFull);
  assert(ask(client, source, kNoFile) == kX1);
}

// Two sources in trouble at the same time do not use up each other's
// request with the full list.
void testSourcesAreIndependent() {
  MiniClient client;
  for (int source = 0; source < kSources; ++source)
    assert(ask(client, source, kUntrusted) == kX1);
  for (int source = 0; source < kSources; ++source)
    assert(ask(client, source, kNoMemory) == kFull);
  for (int source = 0; source < kSources; ++source)
    assert(ask(client, source, kNoFile) == kX1);
}

}  // namespace
}  // namespace uspmini

int main() {
  using namespace uspmini;
  static_assert(kFuelFileCount == 2, "the test asks both fuel files");
  for (int source = 0; source < kSources; ++source)
    for (const Answer& second : {kNoMemory, kUntrusted, kNoFile})
      testOneFullListRequest(source, second);
  testSourcesAreIndependent();
  std::puts("PASS: fuel and calendar requests: X1, one full list request, X1");
}
