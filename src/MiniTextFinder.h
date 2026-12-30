#pragma once
// Looks for a short text in an answer that is read byte by byte. Used for the
// backup outage schedule (MiniPowerBackup.h) and for the report of
// alerts.in.ua (MiniBallisticReport.h).
#include <stdint.h>
#include "MiniFlashText.h"   // USP_TEXT_BYTE

namespace uspmini {
/** Looks for one short text in a stream of bytes. */
class TextFinder {
 public:
  /**
   * Take the next byte. `text` is kept in flash (PSTR()).
   *
   * The texts used here never begin again inside themselves, so after a
   * wrong byte it is enough to look at that byte as a new beginning.
   *
   * @return true when this byte completes `text`.
   */
  bool feed(char c, const char* text) {
    if (c != char(USP_TEXT_BYTE(text, at_))) at_ = 0;
    if (c == char(USP_TEXT_BYTE(text, at_))) ++at_;
    if (USP_TEXT_BYTE(text, at_)) return false;
    at_ = 0;
    return true;
  }

 private:
  uint8_t at_ = 0;
};
}  // namespace uspmini
