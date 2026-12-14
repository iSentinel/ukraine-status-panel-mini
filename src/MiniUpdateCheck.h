#pragma once
// Check for a newer firmware, done by the panel itself (MiniClient).
//
// About every 12 hours the panel reads the small list of the latest release
// (firmware/latest.json in the project's GitHub repository; the C2,
// NM-TV-154 and Pro boards read a list of their own, see kUpdateUrl). When
// that list
// has a file for the panel's own build (FW_VARIANT: the same set of
// features) and its version is newer than the running one, the panel shows
// the new version on the clock screen and in its web page. Nothing is
// downloaded or installed by the panel: the owner installs the update with
// the button in the web page.
#include <ArduinoJson.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The list this build reads. A panel takes at most 2048 bytes of it
// (kBodyMax in MiniClient.cpp, the same in the released 0.5.x panels), so
// latest.json stays with the ESP8266 and SDC2 builds, and each board added
// in 0.6.0 has a list of its own: latest-c2.json, latest-nmtv.json,
// latest-pro.json. tools/build_release_set.py writes all of them.
#if defined(USP_BOARD_C2) || defined(USP_BOARD_NMTV) || defined(USP_BOARD_PRO)
#include "BoardTarget.h"   // FW_BOARD: "c2", "nmtv" or "pro"
#define USP_UPDATE_LIST "latest-" FW_BOARD ".json"
#else
#define USP_UPDATE_LIST "latest.json"
#endif

namespace uspmini {
constexpr char kUpdateUrl[] =
    "https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/main/firmware/" USP_UPDATE_LIST;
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

// One build in latest.json: its name there (FW_VARIANT), the end of its
// file name after "usp-mini-<version>", and the largest file its board
// takes. The web page (webui.html, BUILD_FILES) has the same table, and
// tools/build_release_set.py makes the files with these names.
struct UpdateBuild {
  const char* variant;
  const char* suffix;
  uint32_t maxSize;
};
constexpr uint32_t kEsp8266MaxSize = 1044464;   // 4 MB flash, 1 MB storage
constexpr uint32_t kSdc2MaxSize = 1572864;      // one 1.5 MB program slot:
                                                // SDC2, C2 and NM-TV-154
constexpr uint32_t kProMaxSize = 2228224;       // one Pro program slot (8 MB)

// The build called `variant`, or nullptr for a name not in the table.
inline const UpdateBuild* updateBuild(const char* variant) {
  static const UpdateBuild kBuilds[] = {
      {"esp8266-noshelly", "", kEsp8266MaxSize},
      {"esp8266", "-shelly", kEsp8266MaxSize},
      {"esp8266-nopower", "-nopower", kEsp8266MaxSize},
      {"esp8266-full", "-shelly", kEsp8266MaxSize},   // 0.4.2 build, now -shelly
#ifndef ARDUINO_ARCH_ESP8266
      // Left out of the ESP8266 builds: there this table takes scarce
      // memory (a few hundred bytes for these rows), and a panel only ever
      // looks up its own build name.
      {"sdc2-noshelly", "-sdc2", kSdc2MaxSize},
      {"sdc2", "-sdc2-shelly", kSdc2MaxSize},
      {"sdc2-nopower", "-sdc2-nopower", kSdc2MaxSize},
      {"c2-noshelly", "-c2", kSdc2MaxSize},
      {"c2", "-c2-shelly", kSdc2MaxSize},
      {"c2-nopower", "-c2-nopower", kSdc2MaxSize},
      {"nmtv-noshelly", "-nmtv", kSdc2MaxSize},
      {"nmtv", "-nmtv-shelly", kSdc2MaxSize},
      {"nmtv-nopower", "-nmtv-nopower", kSdc2MaxSize},
      {"pro-noshelly", "-pro", kProMaxSize},
      {"pro", "-pro-shelly", kProMaxSize},
      {"pro-nopower", "-pro-nopower", kProMaxSize},
#endif
  };
  for (const auto& b : kBuilds)
    if (variant && !strcmp(variant, b.variant)) return &b;
  return nullptr;
}

// True for exactly 64 characters 0-9 and a-f: a SHA-256 written out.
inline bool sha256Text(const char* s) {
  if (!s) return false;
  size_t n = 0;
  for (; s[n]; ++n)
    if (!((s[n] >= '0' && s[n] <= '9') || (s[n] >= 'a' && s[n] <= 'f'))) return false;
  return n == 64;
}

// True when one file entry of latest.json is complete and right for
// `build`: the exact file name of that build and version (so the other
// board's file never fits), a SHA-256 and a whole size the board takes.
inline bool validUpdateFile(JsonVariantConst file, const char* version, const UpdateBuild& build) {
  const char* name = file["name"] | "";
  char expected[48];
  snprintf(expected, sizeof(expected), "usp-mini-%s%s.bin", version, build.suffix);
  if (strcmp(name, expected) || !sha256Text(file["sha256"] | "")) return false;
  if (!file["size"].is<uint32_t>()) return false;
  const uint32_t size = file["size"].as<uint32_t>();
  return size > 0 && size <= build.maxSize;
}

// Read latest.json. `out` gets the version from the list when the list has
// a file for `variant` and that version is newer than `current`; otherwise
// it is left empty. Returns false when the list is not valid: no plain
// version, no "files" object, or a broken entry for this panel's build.
// A list without an entry for this build is valid and offers nothing.
inline bool newerFirmware(JsonVariantConst list, const char* variant,
                          const char* current, char (&out)[kUpdateVersionMax]) {
  out[0] = 0;
  const char* version = list["version"] | "";
  if (!plainVersion(version) || !list["files"].is<JsonObjectConst>()) return false;
  JsonVariantConst file = list["files"][variant];
  const UpdateBuild* build = updateBuild(variant);
  if (file.isNull() || !build) return true;   // nothing for this build
  if (!validUpdateFile(file, version, *build)) return false;
  // A running version that is not plain (a test build) offers nothing.
  if (plainVersion(current) && compareVersions(version, current) > 0)
    strlcpy(out, version, sizeof(out));
  return true;
}
}  // namespace uspmini
