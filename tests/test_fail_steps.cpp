// Host test of src/MiniFailSteps.h: a failed request is counted at the step
// where it ended, and /api/status shows the counts (issue #518).
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

static size_t hostStrlcpy(char* dst, const char* src, size_t cap) {
  const size_t len = std::strlen(src);
  if (cap) {
    const size_t n = len < cap - 1 ? len : cap - 1;
    std::memcpy(dst, src, n);
    dst[n] = 0;
  }
  return len;
}
#define strlcpy hostStrlcpy
#include "StatusJson.h"
#undef strlcpy
#include "MiniFailSteps.h"

using uspmini::failStep;
using uspmini::FailStep;
using uspmini::FailSteps;

namespace {
// Collects what the status writer sends.
class Capture : public smalltv::Sink {
 public:
  bool write(const char* data, size_t n) override {
    body.append(data, n);
    return true;
  }
  std::string body;
};
std::string statusOf(const FailSteps& steps) {
  Capture sink;
  smalltv::PieceWriter<17> out(sink);
  smalltv::writeFailSteps(out, steps);
  out.flush();
  return sink.body;
}

void testStep() {
  // Without an answer: the step that was reached.
  for (FailStep step : {FailStep::Name, FailStep::Connection, FailStep::Tls, FailStep::Answer})
    assert(failStep(true, step, -1, false, 0) == step);
  assert(failStep(true, FailStep::Tls, -1, false, 62) == FailStep::Tls);
  // The panel itself had no memory: not a failure of the network.
  assert(failStep(true, FailStep::Connection, -1, false, uspmini::kTlsNoMemory) == FailStep::PutOff);
  assert(failStep(true, FailStep::Name, 0, false, 0) == FailStep::PutOff);
  // An answer: an error of the server, or a good code with a bad body.
  assert(failStep(true, FailStep::Answer, 429, false, 0) == FailStep::Refused);
  assert(failStep(true, FailStep::Answer, 200, true, 0) == FailStep::Answer);
  // Without Wi-Fi nothing else is to blame.
  assert(failStep(false, FailStep::Name, -1, false, 0) == FailStep::Wifi);
}

void testCounts() {
  FailSteps steps;
  assert(statusOf(steps) == ",\"miniFailSteps\":{}");
  steps.note(FailStep::Tls);
  steps.note(FailStep::Tls);
  steps.note(FailStep::PutOff);
  assert(statusOf(steps) == ",\"miniFailSteps\":{\"tls\":2,\"putOff\":1}");
  for (long i = 0; i < 70000; ++i) steps.note(FailStep::Name);
  assert(steps.of(FailStep::Name) == 65535);   // stops at its largest value

  FailSteps all;
  for (uint8_t i = 0; i < uspmini::kFailStepCount; ++i) all.note(FailStep(i));
  assert(statusOf(all) ==
         ",\"miniFailSteps\":{\"name\":1,\"connection\":1,\"tls\":1,\"answer\":1,"
         "\"refused\":1,\"wifi\":1,\"putOff\":1}");
}
}  // namespace

int main() {
  testStep();
  testCounts();
  std::puts("fail steps: ok");
}
