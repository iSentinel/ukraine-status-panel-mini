// Host test for BuildId.h: the build line on the Wi-Fi setup screen.
#include <cassert>
#include <cstdio>
#include <cstring>

#include "BuildId.h"

// Turns version and commit into the screen line; asserts the result.
static void expect(const char* commit, const char* shown) {
  char out[48];
  uspmini::buildLabel("0.6.0", commit, out, sizeof(out));
  if (strcmp(out, shown) != 0) {
    std::printf("commit %s: got \"%s\", want \"%s\"\n", commit, out, shown);
    assert(false);
  }
}

int main() {
  const char* full =
      "3b6cf4ad9edb89ff7c56e7686b13b0aa998bae1ee41a1292ccb95b81c74f58bd";
  char dirty[80];
  char unchecked[80];
  std::snprintf(dirty, sizeof(dirty), "%s-dirty", full);
  std::snprintf(unchecked, sizeof(unchecked), "%s-unchecked", full);
  // A clean build: the first 12 characters.
  expect(full, "0.6.0 3b6cf4ad9edb");
  // The ending stays: such a build is not exactly that commit.
  expect(dirty, "0.6.0 3b6cf4ad9edb-dirty");
  expect(unchecked, "0.6.0 3b6cf4ad9edb-unchecked");
  // No git: shown as it is.
  expect("unknown", "0.6.0 unknown");
  // A small buffer cuts the line but never overflows.
  char tiny[8];
  uspmini::buildLabel("0.6.0", full, tiny, sizeof(tiny));
  assert(std::strcmp(tiny, "0.6.0 3") == 0);
  std::puts("test_build_label: all passed");
  return 0;
}
