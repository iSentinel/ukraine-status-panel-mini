#pragma once
#include <stdint.h>

// When the panel goes back to normal work after a crash.
//
// After a crash the panel starts without screens and downloads and keeps
// only the web page, so that a firmware that crashes at once can still be
// replaced. Most crashes happen once, and a panel that nobody looks after
// must not stay without alerts, so it restarts by itself. When it crashes
// again, it comes back here and the pause starts over: the web page is
// within reach for at least three minutes each time.
namespace uspmini {
constexpr uint32_t kCrashIdleMs = 180000UL;   // 3 minutes without a visitor
// A program that opens the page again and again must not hold the panel
// here for good. A firmware upload is never cut off by this limit: the
// main loop does not run until the upload is over.
constexpr uint32_t kCrashMaxMs = 900000UL;    // 15 minutes in any case
/**
 * True when the panel should restart normally.
 *
 * @param now      millis(), the time since this start.
 * @param lastUsed millis() when a person last opened the web page or was
 *                 joined to the hotspot; 0 when nobody has been there.
 */
inline bool crashRestartDue(uint32_t now, uint32_t lastUsed) {
  return now >= kCrashMaxMs || now - lastUsed >= kCrashIdleMs;
}
}
