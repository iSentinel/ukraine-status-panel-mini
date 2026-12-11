#pragma once
// Check for a newer firmware, done by the panel itself (MiniClient).
//
// About every 12 hours the panel reads the small list of the latest release
// (firmware/latest.json in the project's GitHub repository). When that list
// has a file for the panel's own build (FW_VARIANT: the same set of
// features) and its version is newer than the running one, the panel shows
// the new version on the clock screen and in its web page. Nothing is
// downloaded or installed by the panel: the owner installs the update with
// the button in the web page.
#include <ArduinoJson.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace uspmini {
constexpr char kUpdateUrl[] =
    "https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/main/firmware/latest.json";
constexpr uint32_t kUpdateFirstMs = 600000;    // first check 10 minutes after start
constexpr uint32_t kUpdatePollMs = 43200000;   // then every 12 hours
constexpr uint32_t kUpdateRetryMs = 3600000;   // after a failed check: in 1 hour
// GitHub serves the list from its cache, which can be up to 5 minutes old.
constexpr uint32_t kUpdateMaxAgeSec = 600;
// The list is small; GitHub's answers fit in this receive buffer. When a
// GitHub answer does not fit, the next check uses a larger one (nextRx).
constexpr uint16_t kUpdateRx = 2048;
constexpr size_t kUpdateVersionMax = 12;       // "999.999.999" and the end mark
// A found newer version is no longer shown when no check has worked for
// this long (2 days): the notice could be out of date.
constexpr uint32_t kUpdateNoticeMs = 172800000;

// Compare two versions such as "0.4.10" and "0.4.9", number by number.
// Returns 1 when `a` is newer, -1 when it is older, 0 when they are the same.
// Both must have passed plainVersion().
inline int compareVersions(const char* a, const char* b) {
  for (int part = 0; part < 3; ++part) {
    char* endA;
    char* endB;
    const unsigned long x = strtoul(a, &endA, 10), y = strtoul(b, &endB, 10);
    if (x != y) return x > y ? 1 : -1;
    a = *endA == '.' ? endA + 1 : endA;
    b = *endB == '.' ? endB + 1 : endB;
  }
  return 0;
}

// True for a version of exactly three numbers with dots between them, such
// as "0.4.2": each number has 1 to 3 digits and does not start with 0
// (except 0 itself). Only such text is compared or shown on the screen. The
// web page (webui.html, plainVersion) uses the same rule.
inline bool plainVersion(const char* text) {
  if (!text) return false;
  for (int part = 0; part < 3; ++part) {
    if (part && *text++ != '.') return false;
    if (*text == '0' && text[1] >= '0' && text[1] <= '9') return false;
    int digits = 0;
    while (*text >= '0' && *text <= '9') { ++text; ++digits; }
    if (digits < 1 || digits > 3) return false;
  }
  return *text == 0;
}

// Read latest.json. `out` gets the version from the list when the list has
// a file for `variant` and that version is newer than `current`; otherwise
// it is left empty. Returns false when the list is not valid.
inline bool newerFirmware(JsonVariantConst list, const char* variant,
                          const char* current, char (&out)[kUpdateVersionMax]) {
  out[0] = 0;
  const char* version = list["version"] | "";
  if (!plainVersion(version)) return false;
  JsonVariantConst file = list["files"][variant];
  if (!file["name"].is<const char*>() || !file["sha256"].is<const char*>())
    return true;   // no file for this build: nothing to offer
  // A running version that is not plain (a test build) offers nothing.
  if (plainVersion(current) && compareVersions(version, current) > 0)
    strlcpy(out, version, sizeof(out));
  return true;
}
}  // namespace uspmini
