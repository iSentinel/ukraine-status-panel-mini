// LoaderRetry.h — whether a failed installation from the Internet is tried
// again.
//
// A weak Wi-Fi can lose an answer although everything is in order (issue
// 527). So a failure of the connection is tried again after a pause. A bad
// file, a full memory or a wrong Wi-Fi password is reported at once.
//
// Pure: no Arduino types, so tests/test_loader_retry.cpp runs it on a
// computer.
#pragma once
#include <stdint.h>
#include <string.h>

namespace loader {

constexpr int kTries = 3;                 // in all, with the first one
constexpr uint32_t kRetryPauseMs = 5000;  // before the next one

// `code` is why try number `tries` (from 1) failed: a reason code of
// LoaderOnline.h or LoaderInstall.h.
inline bool worthRetry(const char* code, int tries) {
  if (!code || tries >= kTries) return false;
  // Later the Wi-Fi is known to be right: the first try has joined it.
  if (tries > 1 && !strcmp(code, "wifi")) return true;
  return !strcmp(code, "time") || !strcmp(code, "list") || !strcmp(code, "download");
}

// Install: once(first) makes one try and returns why it failed, or nullptr;
// pause(number) waits before the try with that number.
template <typename Once, typename Pause>
void runTries(Once once, Pause pause) {
  for (int tries = 1; worthRetry(once(tries == 1), tries); tries++) pause(tries + 1);
}

}  // namespace loader
