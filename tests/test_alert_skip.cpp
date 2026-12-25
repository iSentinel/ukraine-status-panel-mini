// Host test for src/MiniAlertSkip.h: the last alert check that was not sent
// for lack of memory stays readable after its retry (issue #307).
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
#include "MiniAlertSkip.h"

using uspmini::AlertSkip;

static int g_failed = 0;

static void check(const char* what, bool ok) {
  printf("%-58s %s\n", what, ok ? "PASS" : "FAIL");
  if (!ok) ++g_failed;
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

// The status part as JSON text.
// Written at `now` ms since the start, when millis() reads the low 32 bits.
static std::string statusOf(const AlertSkip& skip, uint64_t now = 100000) {
  Capture sink;
  smalltv::PieceWriter<17> out(sink);
  smalltv::jsonout::raw(out, "{\"x\":0");
  smalltv::writeAlertSkip(out, skip, uint32_t(now / 1000), uint32_t(now));
  smalltv::writeStatusEnd(out);
  return sink.body;
}

int main() {
  AlertSkip skip;
  skip.finish(1000, "", 31000, 25000);
  skip.finish(2000, "HTTP 500", 31000, 25000);
  check("good and failed checks: nothing recorded", !skip.known);
  check("status without a skip: no field", statusOf(skip) == "{\"x\":0}");

  skip.finish(76000, "TLS heap before trust", 28500, 25464);
  check("skip: memory figures and step kept",
        skip.known && skip.waiting && !skip.afterTrust && skip.at == 76000 &&
        skip.free == 28500 && skip.block == 25464);
  check("status before the retry: no goodAfterMs",
        statusOf(skip) == "{\"x\":0,\"miniAlertSkip\":{\"at\":76,\"stage\":\"pre-trust\","
                          "\"free\":28500,\"block\":25464}}");
  skip.finish(77000, "connect", 31000, 25000);
  check("a check that failed otherwise does not end the wait",
        skip.waiting && skip.goodSince == 0);
  skip.finish(79500, "", 31000, 25816);
  check("good retry: its time is noted, the figures stay",
        !skip.waiting && skip.goodAfterMs == 3500 && skip.free == 28500);
  check("status after the retry",
        statusOf(skip) == "{\"x\":0,\"miniAlertSkip\":{\"at\":76,\"stage\":\"pre-trust\","
                          "\"free\":28500,\"block\":25464,\"goodAfterMs\":3500}}");
  skip.finish(90000, "", 31000, 25816);
  check("a later good check is counted, the time stays",
        skip.goodAfterMs == 3500 && skip.goodSince == 2);
  skip.finish(100000, "HTTP 500", 31000, 25816);
  check("a failed check starts the count again", skip.goodSince == 0 && !skip.waiting);
  for (int i = 0; i < 300; ++i) skip.finish(110000, "", 31000, 25816);
  check("the count stops at its largest value", skip.goodSince == 255);
  skip.placeChanged();
  check("another alert place: the count starts again, the record stays",
        skip.goodSince == 0 && skip.known && skip.free == 28500);

  skip.finish(0xFFFFFC00u, "TLS heap after trust", 26000, 7000);
  check("next skip replaces the record",
        skip.afterTrust && skip.waiting && skip.goodSince == 0 && skip.goodAfterMs == 0 && skip.free == 26000);
  AlertSkip moved = skip;
  moved.placeChanged();
  moved.finish(0x00000400u, "", 31000, 25000);
  check("place changed before a good check: no time is given",
        moved.goodAfterMs == 0 && moved.goodSince == 1 &&
        statusOf(moved).find("goodAfterMs") == std::string::npos);
  skip.finish(0x00000400u, "", 31000, 25000);
  check("the clock wraps around: the time stays right", skip.goodAfterMs == 0x800);

  // 50 days after the start: millis() went round once, the uptime did not.
  AlertSkip late;
  const uint64_t now = 50ull * 86400 * 1000;
  late.finish(uint32_t(now) - 5000, "TLS heap before trust", 28500, 25464);
  check("status after millis() went round: the moment on the uptime's scale",
        statusOf(late, now).find("\"at\":4319995,") != std::string::npos);

  printf("%s: %d failed\n", g_failed ? "FAIL" : "PASS", g_failed);
  return g_failed ? 1 : 0;
}
