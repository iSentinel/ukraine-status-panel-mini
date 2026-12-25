// Host test of MiniSourceFails.h and its part of /api/status: how often
// each data source failed since the start (audit A10).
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

int main() {
  SourceFails fails;
  assert(statusOf(fails) == "{\"x\":0,\"miniFails\":{}}");

  // A good answer does not count and does not clear the count.
  fails.note(Source::Weather, true);
  fails.note(Source::Fuel, false);
  fails.note(Source::Weather, false);
  fails.note(Source::Weather, true);
  fails.note(Source::Weather, false);
  assert(fails.of(Source::Weather) == 2 && fails.of(Source::Fuel) == 1);
  assert(statusOf(fails) == "{\"x\":0,\"miniFails\":{\"weather\":2,\"fuel\":1}}");

  // The count stops at its largest value.
  for (int i = 0; i < 70000; ++i) fails.note(Source::Shelly, false);
  assert(fails.of(Source::Shelly) == 65535);

  // Every source has its own name.
  SourceFails all;
  for (uint8_t i = 0; i < uspmini::kSourceCount; ++i) all.note(Source(i), false);
  assert(statusOf(all) ==
         "{\"x\":0,\"miniFails\":{\"weather\":1,\"weather2\":1,\"air\":1,\"power\":1,\"targets\":1,"
         "\"map\":1,\"currency\":1,\"crypto\":1,\"fuel\":1,\"sports\":1,\"update\":1,\"shelly\":1,\"svitlobot\":1,"
         "\"backup\":1}}");
  std::puts("source fails: ok");
}
