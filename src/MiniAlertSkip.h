#pragma once
// The last alert check that was not sent for lack of memory (issue #307).
//
// /api/status shows the error text and the memory figures of the latest
// check only. A skipped check is tried again 3 s later (MiniPollPolicy.h),
// and a good retry replaces them before anyone reads them. This record
// stays until the next skip, so the reason can be read later.
// Only plain C++ here, so the host test can check it
// (tests/test_alert_skip.cpp).
#include <stdint.h>
#include "MiniFlashText.h"    // textStartsWith(): the reason may be in flash
#include "MiniPollPolicy.h"   // skippedForMemory()

namespace uspmini {

struct AlertSkip {
  uint32_t at = 0;            // millis() of the skipped check
  uint32_t free = 0;          // free memory the check saw, bytes
  uint32_t block = 0;         // largest free block it saw, bytes
  uint32_t goodAfterMs = 0;   // time from the skip to the next good check of the
                              // same alert place; 0: none came
  bool known = false;         // false: no check was skipped since the start
  bool waiting = false;       // the first good check since the skip is still to come
  bool afterTrust = false;    // refused after the certificates were loaded
  uint8_t goodSince = 0;      // good checks in a row since the skip, stops at 255

  /**
   * Called after every alert check.
   *
   * @param now   millis().
   * @param error what the check left, empty after a good answer.
   * @param heap  free memory seen by the last memory check, bytes. A
   *              refused check ends the request at once, so after a skip
   *              these are the figures that refused it (admitTls()).
   * @param most  largest free block it saw, bytes.
   */
  void finish(uint32_t now, const char* error, uint32_t heap, uint32_t most) {
    if (skippedForMemory(error)) {
      at = now;
      free = heap;
      block = most;
      goodAfterMs = 0;
      goodSince = 0;
      known = waiting = true;
      afterTrust = textStartsWith(error, "TLS heap after");
      return;
    }
    if (!textEmpty(error)) { goodSince = 0; return; }
    if (goodSince < 255) ++goodSince;
    if (waiting) {
      goodAfterMs = now - at;
      waiting = false;
    }
  }

  /** The alert place changed, or alerts were switched on again: good
   *  checks from before no longer count. The record itself stays. Without
   *  a good check until now it keeps none: one of the new place would say
   *  nothing about how long the old place went without an answer. */
  void placeChanged() {
    goodSince = 0;
    waiting = false;
  }
};

}  // namespace uspmini
