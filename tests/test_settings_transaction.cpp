// Host test for checkedSettingsTransaction() in MiniSettingsIntegrity.h:
// the settings change of POST /api/config and of a backup restore.
//
// It checks that:
// - a good change is kept and the observer sees the old and new settings;
// - a refused change or a failed save puts the old settings back;
// - the copy for the rollback is made in the heap, not on the stack
//   (the ESP8266 has 4 KB of stack for the sketch), and with no memory for
//   it, or for one of its texts, nothing is changed at all.
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <new>
#include <string>

#define USP_MINI_ALERT_RELAY 1
#include "MiniSettingsIntegrity.h"

// A text like Arduino String: its copy can lose the text when there is no
// memory for it. `failCopies` makes every copy come out empty.
struct FakeText {
  std::string value;
  static bool failCopies;
  FakeText(const char* text = "") : value(text) {}
  FakeText(const FakeText& other) : value(failCopies ? "" : other.value) {}
  FakeText(FakeText&&) = default;
  FakeText& operator=(const FakeText&) = default;
  FakeText& operator=(FakeText&&) = default;
  size_t length() const { return value.size(); }
  const char* c_str() const { return value.c_str(); }
};
bool FakeText::failCopies = false;

// A small stand-in for Settings: the same field names the checks read.
struct FakeWifi {
  FakeText ssid, pass;
};
struct FakeClock {
  FakeText tz, tzPosix, lang;
  bool sameTexts(const FakeClock& other) const {
    return tz.value == other.tz.value && tzPosix.value == other.tzPosix.value &&
           lang.value == other.lang.value;
  }
};
struct FakeAuth {
  FakeText user, pass;
};
struct FakeRelay {
  bool copied = true;   // false: no memory for the copy
  bool copiedTo(const FakeRelay&) const { return copied; }
};
struct FakeSettings {
  FakeWifi wifi[4] = {{"Home", "secret-1"}};
  unsigned wifiCount = 1;
  FakeText hostname = "usp-ultra-a1b2c3";
  FakeText apSsid = "USP", apPass = "12345678";
  bool apBlocked = false;
  bool integrityFailed = false;
  FakeClock clock;
  FakeAuth auth;
  FakeRelay alertRelay;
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

// A failed save also puts back texts and arrays, not only numbers.
static void failedSaveRestoresTextsAndArrays() {
  FakeSettings s;
  s.bulk[0] = 'a';
  const bool ok = checkedSettingsTransaction(
      s,
      [](FakeSettings& v) {
        v.hostname = "usp-other";
        v.wifi[0].pass = "changed-2";
        v.clock.tz = "Europe/Warsaw";
        v.bulk[0] = 'b';
        return true;
      },
      [](const FakeSettings&) { return false; },
      [](const FakeSettings&, const FakeSettings&) {});
  assert(!ok);
  assert(s.hostname.value == "usp-ultra-a1b2c3");
  assert(s.wifi[0].pass.value == "secret-1");
  assert(s.clock.tz.value.empty());
  assert(s.bulk[0] == 'a');
}

// A text that could not be copied (no memory for it) stops the change
// before anything runs: no apply, no save, no observer, nothing changed.
static void lostTextCopyChangesNothing() {
  FakeSettings s;
  bool applied = false, saved = false, observed = false;
  FakeText::failCopies = true;
  const bool ok = checkedSettingsTransaction(
      s,
      [&](FakeSettings& v) { applied = true; v.brightness = 80; return true; },
      [&](const FakeSettings&) { saved = true; return true; },
      [&](const FakeSettings&, const FakeSettings&) { observed = true; });
  FakeText::failCopies = false;
  assert(!ok && !applied && !saved && !observed);
  assert(s.brightness == 50);
  assert(s.hostname.value == "usp-ultra-a1b2c3");
  assert(s.wifi[0].pass.value == "secret-1");
}

// The same when only the settings of the own alert server were not copied.
static void lostRelayCopyChangesNothing() {
  FakeSettings s;
  s.alertRelay.copied = false;
  bool observed = false;
  assert(!change(s, true, observed));
  assert(!observed && s.brightness == 50);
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
  failedSaveRestoresTextsAndArrays();
  lostTextCopyChangesNothing();
  lostRelayCopyChangesNothing();
  unusableChangeIsRefused();
  noMemoryChangesNothing();
  std::puts("test_settings_transaction: all passed");
  return 0;
}
