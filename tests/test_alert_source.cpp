// Which server is asked for the alerts of a region (src/MiniAlertSource.h).
// Build: g++ -std=c++17 -I src tests/test_alert_source.cpp
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include "MiniAlertSource.h"

using namespace uspmini;

namespace {
constexpr auto kSiren = AlertServer::Siren;
constexpr auto kNeptun = AlertServer::Neptun;

AlertCheckEnd good() { return {true, 200, false, false}; }
AlertCheckEnd lost() { return {false, -1, false, false}; }
AlertCheckEnd refused() { return {false, 429, false, false}; }
AlertCheckEnd noMemory() { return {false, 0, true, false}; }

void testFirstFailureGoesToNeptunSoon() {
  AlertSource source;
  source.reset(true);
  assert(source.choose(0) == kSiren);
  assert(!source.finish(good(), 1000) && source.server() == kSiren);
  assert(source.finish(lost(), 12000) && source.server() == kNeptun);
}

// Back to siren.pp.ua after five minutes; a new failure costs one check.
void testSirenGetsAnotherTry() {
  AlertSource source;
  source.reset(true);
  source.finish(lost(), 0);
  source.finish(good(), 5000);
  assert(source.choose(AlertSource::kSirenRetryMs - 1) == kNeptun);
  assert(source.choose(AlertSource::kSirenRetryMs) == kSiren);
  assert(source.finish(lost(), 310000) && source.choose(315000) == kNeptun);
}

// Both fail: they take turns, with the usual pauses.
void testBothFail() {
  AlertSource source;
  source.reset(true);
  assert(source.finish(lost(), 0) && source.server() == kNeptun);
  assert(!source.finish(lost(), 5000) && source.server() == kSiren);
  assert(!source.finish(lost(), 20000) && source.server() == kNeptun);
}

// A server that asked for a pause is not asked again within two minutes.
void testRefusedServerRests() {
  AlertSource source;
  source.reset(true);
  assert(source.finish(refused(), 0) && source.server() == kNeptun);
  assert(!source.finish(lost(), 60000) && source.server() == kNeptun);
  source.finish(lost(), AlertSource::kRefusedMs);
  assert(source.server() == kSiren);
}

// Short memory for a moment changes nothing; twice in a row does. A check
// that was not sent for another reason, or needs a larger buffer, stays.
void testWhatIsNotTheServersFault() {
  AlertSource source;
  source.reset(true);
  assert(!source.finish(noMemory(), 0) && source.server() == kSiren);
  source.finish(good(), 3000);
  source.finish(noMemory(), 13000);
  assert(source.server() == kSiren);
  source.finish(noMemory(), 16000);
  assert(source.server() == kNeptun);
  source.reset(true);
  source.finish({false, 0, false, false}, 0);     // no Wi-Fi
  source.finish({false, -1, false, true}, 1000);  // a record that did not fit
  assert(source.server() == kSiren);
}

// A district that siren.pp.ua does not know is always left to NEPTUN.
void testUnknownDistrict() {
  AlertSource source;
  source.reset(false);
  assert(source.choose(0) == kNeptun);
  source.finish(lost(), 0);
  assert(source.choose(10 * AlertSource::kSirenRetryMs) == kNeptun);
}
}  // namespace

int main() {
  testFirstFailureGoesToNeptunSoon();
  testSirenGetsAnotherTry();
  testBothFail();
  testRefusedServerRests();
  testWhatIsNotTheServersFault();
  testUnknownDistrict();
  std::puts("PASS: alert source: siren.pp.ua first, NEPTUN when it fails");
}
