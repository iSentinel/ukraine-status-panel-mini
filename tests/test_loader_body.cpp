// The loader reads answers of GitHub with limits (src/loader/LoaderBody.h).
// This test plays connections that are quick, slow, silent and cut off,
// with a pretend clock.
//
// Build: g++ -std=c++17 -I src tests/test_loader_body.cpp
#include <cstdio>
#include <cstring>
#include <string>

#include "loader/LoaderBody.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

static uint32_t gNow = 0;   // the pretend clock, in milliseconds

// Sends `portion` bytes every `everyMs`, `total` bytes in all, then closes
// the connection or stays silent.
struct Line {
  uint32_t total, portion, everyMs;
  bool closes = true;
  uint32_t given = 0;
  uint32_t start = gNow;

  uint32_t arrived() const {
    const uint64_t all = uint64_t((gNow - start) / everyMs + 1) * portion;
    return all < total ? uint32_t(all) : total;
  }
  int available() { return int(arrived() - given); }
  bool connected() { return !closes || arrived() < total; }
  int read(uint8_t* out, size_t want) {
    const size_t n = want < size_t(available()) ? want : size_t(available());
    for (size_t i = 0; i < n; i++) out[i] = uint8_t(given++);
    return int(n);
  }
};

// The last `late` bytes and the end of the connection arrive together, right
// after available() has found nothing (issue 445).
struct LateLine : Line {
  uint32_t late;
  bool ended = false;
  LateLine(uint32_t all, uint32_t lateBytes) : Line{all, all, 1}, late(lateBytes) {}

  int available() {
    if (ended) return int(total - given);
    const int now = int(total - late - given);
    ended = now == 0;
    return now;
  }
  bool connected() { return !ended; }
  int read(uint8_t* out, size_t want) {
    const size_t left = (ended ? total : total - late) - given;
    const size_t n = want < left ? want : left;
    for (size_t i = 0; i < n; i++) out[i] = uint8_t(given++);
    return int(n);
  }
};

static const loader::BodyLimits kLimits = {15000, 30000};
static std::string gGot;   // what was passed on

template <typename Connection>
static bool run(Connection line, uint32_t size) {
  gGot.clear();
  return loader::readBody(
      line, size, kLimits,
      [](const uint8_t* data, size_t n) {
        gGot.append(reinterpret_cast<const char*>(data), n);
        return true;
      },
      [] { return gNow; }, [] { gNow += 1; });
}

static bool inOrder() {
  for (size_t i = 0; i < gGot.size(); i++)
    if (uint8_t(gGot[i]) != uint8_t(i)) return false;
  return true;
}

int main() {
  check("a quick body arrives whole", run(Line{5000, 1000, 1}, 5000) && gGot.size() == 5000 && inOrder());
  check("bytes after the promised size are not read", run(Line{5000, 5000, 1}, 1500) && gGot.size() == 1500);
  check("a cut-off body is refused", !run(Line{4999, 1000, 1}, 5000));

  check("the last byte may come together with the end", run(LateLine{1, 1}, 1) && gGot.size() == 1);
  check("so may more than one piece", run(LateLine{3000, 1200}, 3000) && gGot.size() == 3000 && inOrder());
  check("a body that ends too early is still refused", !run(LateLine{2999, 1200}, 3000));

  uint32_t begin = gNow;
  check("silence is refused", !run(Line{100, 100, 1, false}, 5000));
  check("silence ends after 15 s", gNow - begin >= 15000 && gNow - begin < 15100);

  // One byte a second never counts as silence.
  begin = gNow;
  check("a trickle is refused", !run(Line{5000, 1, 1000, false}, 5000));
  check("a trickle ends after 30 s", gNow - begin >= 30000 && gNow - begin < 30100);

  gNow = 0xFFFFFF00u;
  check("the clock may pass its end", run(Line{2000, 10, 5}, 2000) && gGot.size() == 2000);

  Line line{5000, 5000, 1};
  const bool stopped = !loader::readBody(
      line, 5000, kLimits, [](const uint8_t*, size_t) { return false; }, [] { return gNow; }, [] { gNow += 1; });
  check("the receiver can stop it after the first piece", stopped && line.given == 512);

  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
