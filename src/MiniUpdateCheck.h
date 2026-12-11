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
// The list is small; GitHub's answers fit in this receive buffer.
constexpr uint16_t kUpdateRx = 2048;
constexpr size_t kUpdateVersionMax = 12;       // "0.10.12" and the end mark

// Compare two versions such as "0.4.10" and "0.4.9", number by number.
// Returns 1 when `a` is newer, -1 when it is older, 0 when they are the same.
inline int compareVersions(const char* a, const char* b) {
  for (int part = 0; part < 4; ++part) {
    char* endA;
    char* endB;
    const unsigned long x = strtoul(a, &endA, 10), y = strtoul(b, &endB, 10);
    if (x != y) return x > y ? 1 : -1;
    a = *endA == '.' ? endA + 1 : endA;
    b = *endB == '.' ? endB + 1 : endB;
  }
  return 0;
}

// True for a version made of digits and dots only, such as "0.4.2". Only
// such text is shown on the screen.
inline bool plainVersion(const char* text) {
  if (!text || !*text || strlen(text) >= kUpdateVersionMax) return false;
  for (; *text; ++text)
    if ((*text < '0' || *text > '9') && *text != '.') return false;
  return true;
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
  if (compareVersions(version, current) > 0) strlcpy(out, version, sizeof(out));
  return true;
}
}  // namespace uspmini
