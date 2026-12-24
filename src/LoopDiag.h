// LoopDiag.h - where the main loop spends its time (issue #307).
//
// Only in builds with USP_MINI_PORTAL_DIAG=1; every other build compiles
// this to nothing. The numbers go out with /api/status (statusPortalDiag).
#pragma once
#include <Arduino.h>
#include "config.h"

namespace loopdiag {

// The parts of one pass of the main loop that are timed.
enum Stage : uint8_t { Net, Web, Screens, Downloads, Aida64, Mqtt, StageCount };

#if USP_MINI_PORTAL_DIAG
struct Totals {
  uint32_t passes = 0;               // passes of the main loop since boot
  uint32_t sumMs[StageCount] = {};   // time spent in each part since boot
  uint32_t maxMs[StageCount] = {};   // longest single run since the last read
  char download = '-';               // the download that is running now
  char slowDownload = '-';           // the download of the longest run
};

inline Totals& totals() {
  static Totals t;
  return t;
}

// Names the download that is about to run: A alert, T targets, W weather,
// M alert map, L local network, P everything else.
inline void mark(char download) { totals().download = download; }

// Times one part of the pass from its creation to the end of its block.
class Scope {
 public:
  explicit Scope(Stage stage) : stage_(stage), start_(millis()) {
    if (stage == Downloads) mark('-');
  }
  ~Scope() {
    Totals& t = totals();
    const uint32_t ms = millis() - start_;
    t.sumMs[stage_] += ms;
    if (ms <= t.maxMs[stage_]) return;
    t.maxMs[stage_] = ms;
    if (stage_ == Downloads) t.slowDownload = t.download;
  }

 private:
  Stage stage_;
  uint32_t start_;
};
#else
inline void mark(char) {}
class Scope {
 public:
  explicit Scope(Stage) {}
};
#endif

}  // namespace loopdiag
