// Host test for checkedSettingsTransaction() in MiniSettingsIntegrity.h:
// the settings change of POST /api/config and of a backup restore.
//
// It checks that:
// - a good change is kept and the observer sees the old and new settings;
// - a refused change or a failed save puts the old settings back;
// - the copy for the rollback is made in the heap, not on the stack
//   (the ESP8266 has 4 KB of stack for the sketch), and with no memory for
//   it nothing is changed at all.
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <new>
#include <string>

#include "MiniSettingsIntegrity.h"

// A small stand-in for Settings: the same field names the checks read.
struct FakeWifi {
  std::string ssid, pass;
};
struct FakeClock {
  std::string tz, tzPosix, lang;
};
struct FakeAuth {
  std::string user, pass;
};
struct FakeSettings {
  FakeWifi wifi[4];
  unsigned wifiCount = 1;
  std::string hostname = "usp-ultra-a1b2c3";
  std::string apSsid = "USP", apPass = "12345678";
  bool apBlocked = false;
  bool integrityFailed = false;
  FakeClock clock;
  FakeAuth auth;
  int brightness = 50;
  char bulk[1500] = {};   // as large as the real settings

  // How many copies were asked from the heap, and whether to refuse them.
  static int heapCopies;
  static bool heapFull;
  static void* operator new(size_t size, const std::nothrow_t& tag) noexcept {
    ++heapCopies;
    return heapFull ? nullptr : ::operator new(size, tag);
  }
  static void operator delete(void* p) noexcept { ::operator delete(p); }
};
int FakeSettings::heapCopies = 0;
bool FakeSettings::heapFull = false;

using uspmini::checkedSettingsTransaction;

// Runs one change from brightness 50 to 80 with the given save result.
// Returns the transaction result; `observed` tells if the observer ran.
static bool change(FakeSettings& s, bool saveOk, bool& observed) {
  observed = false;
  return checkedSettingsTransaction(
      s,
      [](FakeSettings& v) { v.brightness = 80; return true; },
      [saveOk](const FakeSettings&) { return saveOk; },
      [&](const FakeSettings& before, const FakeSettings& after) {
        observed = before.brightness == 50 && after.brightness == 80;
      });
}

// A good change is kept, and the observer gets the old and new values.
static void goodChangeIsKept() {
  FakeSettings s;
  FakeSettings::heapCopies = 0;
  bool observed = false;
  assert(change(s, true, observed));
  assert(observed);
  assert(s.brightness == 80);
  assert(FakeSettings::heapCopies == 1);   // the copy came from the heap
}

// A failed save puts the old settings back and skips the observer.
static void failedSaveRollsBack() {
  FakeSettings s;
  bool observed = true;
  assert(!change(s, false, observed));
  assert(!observed);
  assert(s.brightness == 50);
}

// A change that makes the settings unusable is not saved.
static void unusableChangeIsRefused() {
  FakeSettings s;
  bool saved = false;
  const bool ok = checkedSettingsTransaction(
      s,
      [](FakeSettings& v) { v.brightness = 80; v.integrityFailed = true; return true; },
      [&](const FakeSettings&) { saved = true; return true; },
      [](const FakeSettings&, const FakeSettings&) {});
  assert(!ok && !saved);
  assert(s.brightness == 50 && !s.integrityFailed);
}

// No memory for the copy: nothing is changed and nothing is saved.
static void noMemoryChangesNothing() {
  FakeSettings s;
  bool applied = false, saved = false;
  FakeSettings::heapFull = true;
  const bool ok = checkedSettingsTransaction(
      s,
      [&](FakeSettings& v) { applied = true; v.brightness = 80; return true; },
      [&](const FakeSettings&) { saved = true; return true; },
      [](const FakeSettings&, const FakeSettings&) {});
  FakeSettings::heapFull = false;
  assert(!ok && !applied && !saved);
  assert(s.brightness == 50);
}

int main() {
  goodChangeIsKept();
  failedSaveRollsBack();
  unusableChangeIsRefused();
  noMemoryChangesNothing();
  std::puts("test_settings_transaction: all passed");
  return 0;
}
