// Host test of the requests for the project's own data files: the two fuel
// files and the three sports files. tests/test_data_file_requests.py cuts the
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
#include "MiniTrustDer.h"   // the real numbers of the certificate lists
#include "MiniWeatherTrust.h"
#define private public   // the test looks at the state of each source
#include "MiniClient.h"
#include "MiniFuelFeed.h"
#undef private

namespace uspmini {
namespace {

// The parts of FetchRequest and FetchReport that these requests use.
struct FetchRequest {
  const char* url;
  TrustRef trust;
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
  const char* body = "{}";   // the file, after a good answer
};
const Answer kUntrusted{-1, kWeatherUntrustedChain, "TLS chain"};
const Answer kNoMemory{0, 0, "TLS heap after trust"};
const Answer kNoFile{404, 0, "HTTP status"};

Answer answer;
TrustRef usedTrust{};   // the certificate list of the last request

bool fetch(const FetchRequest& rq, JsonDocument& doc, const FetchReport& out) {
  usedTrust = rq.trust;
  out.diag.status = answer.status;
  out.diag.tls = answer.tls;
  out.error = answer.error;
  if (!*answer.error) deserializeJson(doc, answer.body);
  return !*answer.error;
}

#include "data_file_code.inc"

}  // namespace
}  // namespace uspmini
#include "MiniFuelFeed.cpp"   // the real requests for the fuel prices
namespace uspmini {
namespace {

constexpr TrustRef kX1 = kWeatherX1;
constexpr TrustRef kFull = kWeatherRoots;

enum Asked { kChains, kAverage, kSports, kF1Tables, kFootball, kSources };

// One request of `source` with the given answer. Returns the certificate
// list that the request used.
TrustRef ask(MiniClient& client, int source, const Answer& next) {
  answer = next;
  usedTrust = TrustRef{};
  if (source >= kSports) client.serviceSports(source - kSports);
  else fuelFeed.ask(client, source);
  return usedTrust;
}

// X1 first; after a chain X1 cannot check one request with the full list,
// whatever that request gives; then X1 again. The others keep X1.
void testOneFullListRequest(int source, const Answer& second) {
  MiniClient client;
  fuelFeed = FuelFeed{};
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
  fuelFeed = FuelFeed{};
  for (int source = 0; source < kSources; ++source)
    assert(ask(client, source, kUntrusted) == kX1);
  for (int source = 0; source < kSources; ++source)
    assert(ask(client, source, kNoMemory) == kFull);
  for (int source = 0; source < kSources; ++source)
    assert(ask(client, source, kNoFile) == kX1);
}

// One fuel file is good, the other one fails. The two share one pause: the
// good file keeps its usual pace and does not hide or shorten the pause of
// the other one, and the pause ends when both are good.
void testMixedFuelFiles() {
  const Answer kGoodChains{200, 0, "",
      R"({"v":1,"t":1797262400,"n":{"okko":{"a95":8190,"t":1797262400}}})"};
  const Answer kGoodAverage{200, 0, "",
      R"({"v":1,"t":1797262400,"n":{"ua":{"a95":8000,"t":1797262400}}})"};
  constexpr uint32_t kMinute = 60000;
  MiniClient client;
  fuelFeed = FuelFeed{};
  fuelFeed.list_ = kFuelAll;
  const auto pause = [&client] { return client.sourceFails_.pauseMinutes(uspmini::Source::Fuel); };
  const auto& average = fuelFeed.files_[kAverage];
  for (uint32_t minutes : {10, 20, 40, 60, 60}) {
    ask(client, kAverage, kNoFile);
    assert(average.delay == minutes * kMinute && pause() == minutes);
    ask(client, kChains, kGoodChains);
    assert(!*fuelFeed.files_[kChains].error && fuelFeed.files_[kChains].delay == kFuelPollMs);
    assert(average.delay == minutes * kMinute && pause() == minutes);
  }
  // A request refused for lack of memory keeps the pause.
  ask(client, kAverage, kNoMemory);
  assert(average.delay == 60 * kMinute && pause() == 60);
  assert(client.sourceFails_.of(uspmini::Source::Fuel) == 5 && client.sourceFails_.unsent() == 1);
  ask(client, kAverage, kGoodAverage);
  assert(!*average.error && average.delay == kFuelPollMs && pause() == 0);
  ask(client, kAverage, kNoFile);
  assert(average.delay == 10 * kMinute);
}

// The three sports files share one growing pause too: a file that is not
// there is asked less and less often while the others work, and the pause
// ends when no wanted file is left without a good answer.
void testSportsPause() {
  constexpr uint32_t kMinute = 60000;
  const Answer goodF1{200, 0, "", R"({"v":1,"t":1797262400,"race":{"n":"a","rows":[]},)"
                                  R"("drivers":{"n":"b","rows":[]},"teams":{"n":"c","rows":[]}})"};
  const Answer goodCalendar{200, 0, "", R"({"v":1,"t":1797262400,"f1":[]})"};
  MiniClient client;
  client.sportsFiles_ = 3;   // the calendar and the Formula 1 tables
  const auto pause = [&client] { return client.sourceFails_.pauseMinutes(uspmini::Source::Sports); };
  const auto& calendar = client.sportsFeeds_[int(SportsFile::Calendar)];
  const auto& tables = client.sportsFeeds_[int(SportsFile::F1)];
  for (uint32_t minutes : {10, 20, 40, 60, 60}) {
    ask(client, kF1Tables, kNoFile);
    assert(tables.delay == minutes * kMinute && pause() == minutes);
    ask(client, kSports, goodCalendar);
    assert(!*calendar.error && calendar.delay == kSportsPollMs && pause() == minutes);
  }
  assert(client.sourceFails_.of(uspmini::Source::Sports) == 5);
  ask(client, kF1Tables, goodF1);
  assert(!*tables.error && tables.delay == kSportsPollMs && pause() == 0);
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
  testMixedFuelFiles();
  testSportsPause();
  std::puts("PASS: fuel and sports requests: X1, one full list request, X1");
}
