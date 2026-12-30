#pragma once
// When the connection to AIDA64 on the PC may open again after it made way
// for an alert check (issue 307).
//
// The connection keeps memory also while the PC is off. When an alert check
// is not sent for lack of memory, the connection is given up. It used to come
// back right after the next good check and took the memory again, so every
// second check could be skipped. Now it comes back when the checks have
// worked for a while and there is room for both, or after a long pause: a
// panel that never has that much memory then loses at most one check for
// each pause.
//
// Only plain C++, so tests/test_aida64_yield.cpp runs it on a computer.
#include <stdint.h>

namespace uspmini {

class Aida64Yield {
 public:
  // Good alert checks in a row before an early return: about a minute.
  static constexpr uint8_t kGoodChecks = 6;
  static constexpr uint32_t kLongPauseMs = 600000;

  /** The connection made way for an alert check. */
  void yielded(uint32_t now) {
    waiting_ = true;
    at_ = now;
  }

  /**
   * True when the connection may open.
   *
   * @param now  millis()
   * @param good good alert checks in a row since the skipped one
   * @param heap free memory now, bytes
   * @param need free memory for the next alert check with the connection
   *             open, bytes
   */
  bool mayOpen(uint32_t now, uint8_t good, uint32_t heap, uint32_t need) const {
    return !waiting_ || (good >= kGoodChecks && heap >= need) || now - at_ >= kLongPauseMs;
  }

  /** The connection has its memory again: the wait is over. */
  void opened() { waiting_ = false; }

 private:
  uint32_t at_ = 0;
  bool waiting_ = false;
};

}  // namespace uspmini
