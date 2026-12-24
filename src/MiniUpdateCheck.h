#pragma once
// Check for a newer firmware, done by the panel itself (MiniClient).
//
// About every 12 hours the panel reads the small list of the latest release
// (firmware/latest.json in the project's GitHub repository; the C2,
// NM-TV-154 and Pro boards read a list of their own, see kUpdateUrl). When
// that list
// has a file for the panel's own build (FW_VARIANT: the same set of
// features) and its version is newer than the running one, the panel shows
// the new version on the clock screen and in its web page, and from time
// to time on the whole screen (MiniUpdateReminder.h). Nothing is
// downloaded or installed by the panel: the owner installs the update with
// the button in the web page.
//
// Test versions. With the setting "Get test versions" the panel reads the
// test list of its board instead (firmware/beta-<board>.json, the same
// shape). That list names the newest build for testers: a test version such
// as "0.6.1-dev3", or the latest release when no newer test build exists.
#include <ArduinoJson.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "MiniFlashText.h"   // USP_SNPRINTF()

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

// The folder of the update lists.
#define USP_UPDATE_FOLDER \
  "https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/main/firmware/"

namespace uspmini {
// The address stays in flash (USP_FLASH): only the request reads it.
constexpr char kUpdateUrl[] USP_FLASH = USP_UPDATE_FOLDER USP_UPDATE_LIST;
constexpr uint32_t kUpdateFirstMs = 600000;    // first check 10 minutes after start
constexpr uint32_t kUpdatePollMs = 43200000;   // then every 12 hours
constexpr uint32_t kUpdateRetryMs = 3600000;   // after a failed check: in 1 hour
// GitHub serves the list from its cache, which can be up to 5 minutes old.
constexpr uint32_t kUpdateMaxAgeSec = 600;
// The list is small; GitHub's answers fit in this receive buffer. When a
// GitHub answer does not fit, the next check uses a larger one (nextRx).
constexpr uint16_t kUpdateRx = 2048;
// Room for a version of up to 20 characters and the end mark: a release
// ("999.999.999") or a test version ("0.6.0-dev14-pr19").
constexpr size_t kUpdateVersionMax = 21;
constexpr size_t kUpdateUrlSize = 128;         // room for the address of a test list
// A found newer version is no longer shown when no check has worked for
// this long (2 days): the notice could be out of date.
constexpr uint32_t kUpdateNoticeMs = 172800000;

// The number of characters that the three numbers of a version take at the
// start of `text`: 5 for "0.4.2" and for "0.4.2-dev3". 0 when `text` does
// not start with three numbers with dots between them, each of 1 to 3
// digits and not starting with 0 (except 0 itself).
inline size_t versionNumbers(const char* text) {
  if (!text) return 0;
  const char* p = text;
  for (int part = 0; part < 3; ++part) {
    if (part && *p++ != '.') return 0;
    if (*p == '0' && p[1] >= '0' && p[1] <= '9') return 0;
    int digits = 0;
    while (*p >= '0' && *p <= '9') { ++p; ++digits; }
    if (digits < 1 || digits > 3) return 0;
  }
  return size_t(p - text);
}

// True for a release version: exactly three numbers, such as "0.4.2". The
// web page (webui.html, plainVersion) uses the same rule.
inline bool plainVersion(const char* text) {
  const size_t numbers = versionNumbers(text);
  return numbers && !text[numbers];
}

// True for a small Latin letter or a digit: what a test label starts with.
inline bool labelStart(char c) {
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

// True for a test version: three numbers, "-" and a label, such as
// "0.6.1-dev3" or "0.6.0-dev14-pr19". The label starts with a small Latin
// letter or a digit and has only such letters, digits, "." and "-". The web
// page (webui.html, testVersion) uses the same rule.
inline bool testVersion(const char* text) {
  const size_t numbers = versionNumbers(text);
  if (!numbers || text[numbers] != '-' || !labelStart(text[numbers + 1])) return false;
  for (const char* p = text + numbers + 1; *p; ++p)
    if (!labelStart(*p) && *p != '.' && *p != '-') return false;
  return true;
}

// Compare the labels of two test versions ("dev3" and "dev14") piece by
// piece: numbers by their value, any other character by its code. So
// "dev14" is newer than "dev3", and a label that continues another one
// ("dev14-pr19" after "dev14") is the newer one. Returns 1, -1 or 0 like
// compareVersions().
inline int compareLabels(const char* a, const char* b) {
  while (*a && *b) {
    const bool numbers = *a >= '0' && *a <= '9' && *b >= '0' && *b <= '9';
    if (!numbers) {
      if (*a != *b) return *a > *b ? 1 : -1;
      ++a;
      ++b;
      continue;
    }
    char* endA;
    char* endB;
    const unsigned long x = strtoul(a, &endA, 10), y = strtoul(b, &endB, 10);
    if (x != y) return x > y ? 1 : -1;
    a = endA;
    b = endB;
  }
  return *a ? 1 : *b ? -1 : 0;
}

// Compare two versions, each a release ("0.4.10") or a test version
// ("0.6.1-dev3"); both must have passed plainVersion() or testVersion().
// Returns 1 when `a` is newer, -1 when it is older, 0 when they are the same.
// The three numbers decide first. With the same numbers a release is newer
// than a test version (the release comes after its test builds), and two
// test versions are compared by their labels.
inline int compareVersions(const char* a, const char* b) {
  for (int part = 0; part < 3; ++part) {
    char* endA;
    char* endB;
    const unsigned long x = strtoul(a, &endA, 10), y = strtoul(b, &endB, 10);
    if (x != y) return x > y ? 1 : -1;
    a = *endA == '.' ? endA + 1 : endA;
    b = *endB == '.' ? endB + 1 : endB;
  }
  // Here `a` and `b` are at the "-" of a test version or at the end.
  if (!*a || !*b) return *a ? -1 : *b ? 1 : 0;
  return compareLabels(a + 1, b + 1);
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
  const char* name = file[USP_KEY("name")] | "";
  // Room for the longest name: "usp-mini-", a version of 20 characters, the
  // longest build ending (13 characters), ".bin" and the end mark.
  char expected[48];
  snprintf(expected, sizeof(expected), "usp-mini-%s%s.bin", version, build.suffix);
  if (strcmp(name, expected) || !sha256Text(file[USP_KEY("sha256")] | "")) return false;
  if (!file[USP_KEY("size")].is<uint32_t>()) return false;
  const uint32_t size = file[USP_KEY("size")].as<uint32_t>();
  return size > 0 && size <= build.maxSize;
}

// Read a release list, or with `beta` the test list of a board. `out` gets
// the version from the list when the list has a file for `variant` and that
// version is newer than `current` (compareVersions); otherwise it is left
// empty. Returns false when the list is not valid: no usable version, no
// "files" object, or a broken entry for this panel's build. A test version
// is valid only in a test list, and only when it fits into `out`.
// A list without an entry for this build is valid and offers nothing.
inline bool newerFirmware(JsonVariantConst list, const char* variant, const char* current,
                          char (&out)[kUpdateVersionMax], bool beta = false) {
  out[0] = 0;
  const char* version = list[USP_KEY("version")] | "";
  const bool usable = plainVersion(version) ||
                      (beta && testVersion(version) && strlen(version) < sizeof(out));
  if (!usable || !list[USP_KEY("files")].is<JsonObjectConst>()) return false;
  JsonVariantConst file = list[USP_KEY("files")][variant];
  const UpdateBuild* build = updateBuild(variant);
  if (file.isNull() || !build) return true;   // nothing for this build
  if (!validUpdateFile(file, version, *build)) return false;
  // A running version of another shape (a private build) offers nothing.
  if ((plainVersion(current) || testVersion(current)) && compareVersions(version, current) > 0)
    strlcpy(out, version, sizeof(out));
  return true;
}

// Write the address of the test list for the board of `variant` into `out`:
// the folder of kUpdateUrl (USP_UPDATE_FOLDER), then "beta-<board>.json",
// where the board is the part of the build name before the first "-"
// ("esp8266" for "esp8266-noshelly"). False when the address does not fit.
inline bool betaListUrl(const char* variant, char* out, size_t capacity) {
  const int board = int(strcspn(variant, "-"));
  const int n = USP_SNPRINTF(out, capacity, USP_UPDATE_FOLDER "beta-%.*s.json", board, variant);
  return board > 0 && n > 0 && size_t(n) < capacity;
}
}  // namespace uspmini
