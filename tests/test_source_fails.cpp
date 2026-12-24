// Host test of MiniSourceFails.h and its part of /api/status: how often
// each data source failed since the start (audit A10), and the pauses of a
// source that does not answer (F22).
// Build and run: python3 tools/run_host_tests.py
#include <cassert>
#include <cstdio>
#include <string>
#include "StatusJson.h"

using uspmini::Source;
using uspmini::SourceFails;

// Collects what the status writer sends.
class Capture : public smalltv::Sink {
 public:
  bool write(const char* data, size_t n) override {
    body.append(data, n);
    return true;
  }
  std::string body;
};

// The status part as JSON text, written in small pieces.
static std::string statusOf(const SourceFails& fails) {
  Capture sink;
  smalltv::PieceWriter<17> out(sink);
  smalltv::jsonout::raw(out, "{\"x\":0");
  smalltv::writeSourceFails(out, fails);
  smalltv::writeStatusEnd(out);
  return sink.body;
}

constexpr uint32_t kMinute = 60000;
constexpr uint32_t kUsual = 10 * kMinute;   // currencyDelay() after a failure

// A failed request to the fuel prices; gives the pause after it in minutes.
static uint32_t failFuel(SourceFails& fails, int status = -1, uint32_t usual = kUsual) {
  return fails.pauseAfter(Source::Fuel, false, status, usual) / kMinute;
}

static void testGrowingPause() {
  SourceFails fails;
  assert(failFuel(fails) == 10);   // the first failure: the usual pause
  uint32_t expected[] = {20, 40, 60, 60};
  for (uint32_t minutes : expected) {
    fails.internetWorks();         // an alert check worked in between
    assert(failFuel(fails) == minutes);
    assert(fails.pauseMinutes(Source::Fuel) == minutes);
  }
  // Another source is not touched, and any good answer ends the pause.
  assert(fails.pauseMinutes(Source::Sports) == 0);
  assert(fails.pauseAfter(Source::Fuel, true, 200, 180 * kMinute) == 180 * kMinute);
  assert(fails.pauseMinutes(Source::Fuel) == 0 && failFuel(fails) == 10);
  // New settings: the source starts again.
  fails.internetWorks();
  assert(failFuel(fails) == 20);
  fails.forgetPause(Source::Fuel);
  fails.internetWorks();
  assert(failFuel(fails) == 10);
}

// Without the Internet every source fails; none of them is to blame.
static void testInternetGone() {
  SourceFails fails;
  fails.internetWorks();
  for (int i = 0; i < 50; ++i) {
    assert(failFuel(fails) == 10);
    assert(fails.pauseAfter(Source::Air, false, -1, kUsual) == kUsual);
    fails.note(Source::Shelly, true);   // the home network still works
  }
  // The Internet is back, the source is still silent: now its pause grows.
  fails.note(Source::Update, true);
  assert(failFuel(fails) == 20 && failFuel(fails) == 20);
}

static void testLimits() {
  using namespace uspmini;
  SourceFails fails;
  // The weather keeps its own first pauses (1, 2, 5 minutes) and its limit.
  const uint32_t usual[] = {1, 2, 5, 5, 5, 5}, expected[] = {1, 2, 5, 10, 15, 15};
  for (int i = 0; i < 6; ++i) {
    fails.internetWorks();
    assert(fails.pauseAfter(Source::Weather, false, 500, usual[i] * kMinute,
                            kLongestWeatherPauseMs) == expected[i] * kMinute);
  }
  // A pause the server asked for (403, 429) is never made shorter.
  assert(failFuel(fails, 429, 60 * kMinute) == 60);
  fails.internetWorks();
  assert(fails.pauseAfter(Source::Power, false, 429, 10 * kMinute, kLongestPowerPauseMs) ==
         10 * kMinute);
  // A request that was not sent counts, but does not change the pause.
  fails.internetWorks();
  assert(fails.pauseAfter(Source::Currency, false, 0, kUsual) == kUsual);
  assert(fails.of(Source::Currency) == 1 && fails.pauseMinutes(Source::Currency) == 0);
}

int main() {
  testGrowingPause();
  testInternetGone();
  testLimits();

  SourceFails fails;
  assert(statusOf(fails) == "{\"x\":0,\"miniFails\":{},\"miniPauses\":{}}");

  // A good answer does not count and does not clear the count.
  fails.note(Source::Weather, true);
  fails.note(Source::Fuel, false);
  fails.note(Source::Weather, false);
  fails.note(Source::Weather, true);
  fails.note(Source::Weather, false);
  assert(fails.of(Source::Weather) == 2 && fails.of(Source::Fuel) == 1);
  assert(statusOf(fails) == "{\"x\":0,\"miniFails\":{\"weather\":2,\"fuel\":1},\"miniPauses\":{}}");
  failFuel(fails);
  assert(statusOf(fails) ==
         "{\"x\":0,\"miniFails\":{\"weather\":2,\"fuel\":2},\"miniPauses\":{\"fuel\":10}}");

  // The count stops at its largest value.
  for (int i = 0; i < 70000; ++i) fails.note(Source::Shelly, false);
  assert(fails.of(Source::Shelly) == 65535);

  // Every source has its own name.
  SourceFails all;
  for (uint8_t i = 0; i < uspmini::kSourceCount; ++i) all.note(Source(i), false);
  assert(statusOf(all) ==
         "{\"x\":0,\"miniFails\":{\"weather\":1,\"weather2\":1,\"air\":1,\"power\":1,\"targets\":1,"
         "\"map\":1,\"currency\":1,\"crypto\":1,\"fuel\":1,\"sports\":1,\"update\":1,\"shelly\":1,\"svitlobot\":1},"
         "\"miniPauses\":{}}");
  std::puts("source fails: ok");
}
