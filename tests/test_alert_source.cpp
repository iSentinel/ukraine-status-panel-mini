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

constexpr uint32_t kUsual = 10000, kError = 30000, kRefusal = 120000;

void testFirstFailureGoesToNeptunSoon() {
  AlertSource source;
  source.reset(true);
  assert(source.ready(0) && source.choose(0) == kSiren);
  assert(source.finish(good(), 1000, kUsual) == kUsual && source.server() == kSiren);
  assert(source.finish(lost(), 12000, kError) == AlertSource::kSoonMs);
  assert(source.server() == kNeptun);
}

// Back to siren.pp.ua after two minutes; a new failure costs one check.
void testSirenGetsAnotherTry() {
  AlertSource source;
  source.reset(true);
  source.finish(lost(), 0, kError);
  source.finish(good(), 5000, kUsual);
  assert(source.choose(AlertSource::kReturnMs - 1) == kNeptun);
  assert(source.choose(AlertSource::kReturnMs) == kSiren);
  assert(source.finish(lost(), 130000, kError) == AlertSource::kSoonMs);
  assert(source.choose(135000) == kNeptun);
}

// Both fail: they take turns, with the usual pauses.
void testBothFail() {
  AlertSource source;
  source.reset(true);
  source.finish(lost(), 0, kError);
  assert(source.finish(lost(), 5000, kError) == kError && source.server() == kSiren);
  assert(source.finish(lost(), 35000, kError) == kError && source.server() == kNeptun);
}

// A server that asked for a pause gets no check within two minutes, also
// when the other one is lost.
void testRefusedServerRests() {
  AlertSource source;
  source.reset(true);
  assert(source.finish(refused(), 0, kRefusal) == AlertSource::kSoonMs);
  assert(source.server() == kNeptun);
  assert(source.finish(lost(), 60000, kError) == kError && source.server() == kNeptun);
  source.finish(lost(), AlertSource::kRestMs, kError);
  assert(source.server() == kSiren);
}

// Both refuse: nobody is asked until the first pause is over, then only the
// server whose pause it was. `start` near the end of millis() tests its wrap.
void testBothRefuse(uint32_t start) {
  AlertSource source;
  source.reset(true);
  source.finish(refused(), start, kRefusal);
  const uint32_t wait = source.finish(refused(), start + 5000, kRefusal);
  assert(wait == AlertSource::kRestMs - 5000);
  for (uint32_t t = 5000; t < AlertSource::kRestMs; t += 1000) assert(!source.ready(start + t));
  const uint32_t end = start + AlertSource::kRestMs;
  assert(source.ready(end) && source.choose(end) == kSiren);
  // Refused again: NEPTUN, but not before its own pause is over.
  assert(source.finish(refused(), end + 1000, kRefusal) == 4000);
  assert(!source.ready(end + 4999));
  assert(source.ready(end + 5000) && source.choose(end + 5000) == kNeptun);
}

// A pause that is over long ago does not come back after millis() wraps.
void testOldPauseStaysOver() {
  AlertSource source;
  source.reset(true);
  source.finish(refused(), 1000, kRefusal);
  assert(source.ready(1000 + AlertSource::kRestMs));
  source.reset(true);
  assert(source.ready(1500) && source.choose(1500) == kSiren);
}

// The alert map asks when NEPTUN rests. The answer has to be right also
// without ready(), which only the checks of a region call.
void testNeptunRests(uint32_t start) {
  AlertSource source;
  source.reset(true);
  source.finish(refused(), start, kRefusal);
  assert(!source.neptunRests(start));   // that was siren.pp.ua
  source.finish(refused(), start + 5000, kRefusal);
  assert(source.neptunRests(start + 5000));
  assert(source.neptunRests(start + 5000 + AlertSource::kRestMs - 1));
  assert(!source.neptunRests(start + 5000 + AlertSource::kRestMs));
}

// A new region does not end the pause of a server.
void testNewPlaceKeepsThePause() {
  AlertSource source;
  source.reset(true);
  source.finish(refused(), 0, kRefusal);
  source.reset(true);
  assert(source.ready(1000) && source.choose(1000) == kNeptun);
  source.finish(refused(), 2000, kRefusal);
  source.reset(true);
  assert(!source.ready(3000));
}

// Short memory for a moment changes nothing; twice in a row does. A check
// that was not sent for another reason, or needs a larger buffer, stays.
void testWhatIsNotTheServersFault() {
  AlertSource source;
  source.reset(true);
  assert(source.finish(noMemory(), 0, 3000) == 3000 && source.server() == kSiren);
  source.finish(good(), 3000, kUsual);
  source.finish(noMemory(), 13000, 3000);
  assert(source.server() == kSiren);
  source.finish(noMemory(), 16000, 3000);
  assert(source.server() == kNeptun);
  source.reset(true);
  source.finish({false, 0, false, false}, 0, kError);     // no Wi-Fi
  source.finish({false, -1, false, true}, 1000, kError);  // a record that did not fit
  assert(source.server() == kSiren);
}

// A district that siren.pp.ua does not know is always left to NEPTUN, and
// nobody is asked during the pause of NEPTUN.
void testUnknownDistrict() {
  AlertSource source;
  source.reset(false);
  assert(source.choose(0) == kNeptun);
  source.finish(lost(), 0, kError);
  assert(source.choose(10 * AlertSource::kReturnMs) == kNeptun);
  const uint32_t at = 5000000;
  assert(source.finish(refused(), at, kRefusal) == AlertSource::kRestMs);
  assert(!source.ready(at + AlertSource::kRestMs - 1));
  assert(source.ready(at + AlertSource::kRestMs));
  assert(source.choose(at + AlertSource::kRestMs) == kNeptun);
}
}  // namespace

int main() {
  testFirstFailureGoesToNeptunSoon();
  testSirenGetsAnotherTry();
  testBothFail();
  testRefusedServerRests();
  testBothRefuse(0);
  testBothRefuse(UINT32_MAX - 3000);
  testBothRefuse(UINT32_MAX - 60000);
  testNeptunRests(0);
  testNeptunRests(UINT32_MAX - 60000);
  testOldPauseStaysOver();
  testNewPlaceKeepsThePause();
  testWhatIsNotTheServersFault();
  testUnknownDistrict();
  std::puts("PASS: alert source: siren.pp.ua first, NEPTUN when it fails");
}
