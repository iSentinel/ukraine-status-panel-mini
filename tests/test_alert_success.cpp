// Tries the record of valid alert answers (src/MiniAlertSuccess.h, review
// A02) and its part of /api/status (writeAlertSuccess, StatusJson.h) on a
// computer. Build and run from the repository folder (ArduinoJson 7 source
// folder needed):
//   g++ -std=c++17 -Wall -Wextra -I src -I tests/host_include
//       -I <ArduinoJson>/src tests/test_alert_success.cpp -o /tmp/test_alert_success
//   /tmp/test_alert_success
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
#include "MiniAlertSuccess.h"

using namespace uspmini;

static int failed = 0;

// Prints one check and counts it when it failed.
static void check(const char* what, bool ok) {
  std::printf("%-55s %s\n", what, ok ? "PASS" : "FAIL");
  if (!ok) failed++;
}

// Collects what the status writer sends.
class Capture : public smalltv::Sink {
 public:
  bool write(const char* data, size_t n) override {
    body.append(data, n);
    return true;
  }
  std::string body;
};

// The status part as JSON text: {"miniAlertGoodChecks":...}.
static std::string statusOf(bool enabled, const AlertSuccess& s, uint32_t now) {
  Capture sink;
  smalltv::PieceWriter<17> out(sink);
  smalltv::jsonout::raw(out, "{\"x\":0");
  smalltv::writeAlertSuccess(out, enabled, s, now);
  smalltv::writeStatusEnd(out);
  return sink.body;
}

// What /api/status sends in each state.
static void statusFields() {
  AlertSuccess s;
  check("status before the first valid answer: count 0, no age",
        statusOf(true, s, 1000) == "{\"x\":0,\"miniAlertGoodChecks\":0}");
  s.finish(2000, "invalid alert");
  check("status after a broken answer only: still no age",
        statusOf(true, s, 3000) == "{\"x\":0,\"miniAlertGoodChecks\":0}");
  s.finish(4000, "");
  check("status right after a valid answer: age 0",
        statusOf(true, s, 4200) == "{\"x\":0,\"miniAlertGoodChecks\":1,\"miniAlertGoodAgeSec\":0}");
  check("status 61 s later: age 61",
        statusOf(true, s, 65000).find("\"miniAlertGoodAgeSec\":61}") != std::string::npos);
  check("status with alerts off: no age",
        statusOf(false, s, 65000) == "{\"x\":0,\"miniAlertGoodChecks\":1}");
  s.forget();
  check("status after a change of alert place: no age, count kept",
        statusOf(true, s, 66000) == "{\"x\":0,\"miniAlertGoodChecks\":1}");
}

int main() {
  AlertSuccess s;
  check("nothing known before the first valid answer", !s.known && s.count == 0);
  s.note(10000);
  check("a valid answer is known and counted", s.known && s.count == 1);
  check("age grows while no valid answer comes", s.ageSec(75000) == 65);
  s.note(80000);
  check("the next valid answer starts the age again", s.ageSec(80999) == 0 && s.count == 2);
  s.forget();
  check("a new alert place forgets the time, keeps the count",
        !s.known && s.count == 2);
  AlertSuccess after;
  after.finish(1000, "");
  after.finish(20000, "invalid alert");
  after.finish(30000, "regional conflicting frame");
  after.finish(40000, "TLS heap before trust");
  after.finish(50000, "TLS connect failed");
  check("failed or broken answers leave the last valid time",
        after.count == 1 && after.ageSec(61000) == 60);
  after.finish(70000, "wifi or NTP");
  check("no Wi-Fi: age keeps growing from the last valid answer",
        after.count == 1 && after.ageSec(130000) == 129);
  after.finish(131000, "");
  check("recovery: the next valid answer starts the age again",
        after.count == 2 && after.ageSec(131500) == 0);
  AlertSuccess outage;
  outage.note(5000);
  // No valid answer for 2^32 ms, the service loop ticking about every
  // 12 days: millis() is back at 5000, the raw difference is 0.
  for (uint32_t step = 1; step <= 4; ++step) outage.tick(5000 + step * 0x40000000UL);
  check("an outage as long as the whole counter stays old",
        outage.capped && outage.ageSec(5000) == kAlertAgeCapMs / 1000);
  check("after the counter wrapped past the old time: still old",
        outage.ageSec(5000 + 1000) == kAlertAgeCapMs / 1000);
  outage.note(9000);
  check("recovery after a long outage: fresh again",
        !outage.capped && outage.ageSec(9500) == 0);
  outage.tick(0x7FFFFFFFUL);
  check("just under the cap is not capped", !outage.capped);
  outage.forget();
  check("a new alert place clears the old state", !outage.known && !outage.capped);
  AlertSuccess wrap;
  wrap.note(0xFFFFF000UL);
  check("the millis() counter wrapping around does not matter", wrap.ageSec(0x1000) == 8);
  AlertSuccess full;
  full.count = UINT32_MAX;
  full.note(1);
  check("the count stops at its largest value", full.count == UINT32_MAX);
  statusFields();
  std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
  return failed ? 1 : 0;
}
