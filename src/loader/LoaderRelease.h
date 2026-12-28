// LoaderRelease.h — which file of the latest release the loader installs.
//
// The list of the latest release (firmware/latest.json in the project's
// GitHub repository, the one the panel's own update check reads) names each
// file with its size and SHA-256. The loader takes the full build for the
// ESP8266 from it, with the Shelly screen: a project rule for the Ultra.
//
// Pure: no Arduino types, so tests/test_loader_release.cpp runs it on a
// computer.
#pragma once
#include <ArduinoJson.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace loader {

// Folder of the releases; the list is latest.json in it.
#ifndef LOADER_FOLDER   // a test build may name another one (factory_test/README.md)
#define LOADER_FOLDER \
  "https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/main/firmware/"
#endif
constexpr char kListUrl[] = LOADER_FOLDER "latest.json";
// The list is about 1.5 KB. The panels take at most 2 KB of it.
constexpr int kListMax = 2048;
// Key of the full ESP8266 build in the list.
constexpr char kBuildKey[] = "esp8266";

struct Release {
  char version[21];
  char url[192];
  char sha256[65];
  uint32_t size;
};

// Only characters that a version of ours has: no "/", so the address cannot
// leave the folder of the releases.
inline bool plainVersion(const char* text, size_t maxLen) {
  if (!text || !*text || strlen(text) > maxLen) return false;
  for (const char* c = text; *c; ++c) {
    const bool good = (*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') ||
                      (*c >= 'A' && *c <= 'Z') || *c == '.' || *c == '-' || *c == '_';
    if (!good) return false;
  }
  return !strstr(text, "..");
}

// 64 hex digits.
inline bool shaText(const char* text) {
  return text && strlen(text) == 64 && strspn(text, "0123456789abcdefABCDEF") == 64;
}

// Read the list into `out`. `room` is the largest file that fits. Returns
// false, with `out` not to be used, when anything is missing or odd.
inline bool readRelease(JsonDocument& list, uint32_t room, Release& out) {
  const char* version = list["version"];
  JsonVariant file = list["files"][kBuildKey];
  const char* name = file["name"];
  const char* sha = file["sha256"];
  out.size = file["size"] | 0u;
  if (!plainVersion(version, sizeof(out.version) - 1) || !name) return false;
  // Exactly the name of this build: a mix-up in the list must not install
  // another one.
  char expected[48];
  snprintf(expected, sizeof(expected), "usp-mini-%s-shelly.bin", version);
  if (strcmp(name, expected) != 0) return false;
  if (!shaText(sha) || !out.size || out.size > room) return false;
  strcpy(out.version, version);
  strcpy(out.sha256, sha);
  const int n = snprintf(out.url, sizeof(out.url), LOADER_FOLDER "%s/%s", version, name);
  return n > 0 && size_t(n) < sizeof(out.url);
}

}  // namespace loader
