// Which failures of the installation from the Internet the loader tries
// again (src/loader/LoaderRetry.h).
//
// Build: g++ -std=c++17 -I src tests/test_loader_retry.cpp
#include <cstdio>
#include <initializer_list>

#include "loader/LoaderRetry.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// How many tries a failure with this code gets when it never goes away.
static int triesOf(const char* code) {
  int tries = 1;
  while (loader::worthRetry(code, tries)) ++tries;
  return tries;
}

int main() {
  for (const char* code : {"time", "list", "download"}) check(code, triesOf(code) == 3);
  for (const char* code : {"wifi", "memory", "flash", "sha256", "crc", "size", "not-esp8266", "truncated", "bad-list"})
    check(code, triesOf(code) == 1);
  check("a Wi-Fi lost after the first try", loader::worthRetry("wifi", 2) && !loader::worthRetry("wifi", 3));
  check("no failure", !loader::worthRetry(nullptr, 1));

  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
