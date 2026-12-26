// Host test of RestartWhy.h: the reason of a start as the owner sees it.
// Build: g++ -std=c++17 -I src tests/test_restart_why.cpp
#include <cstdio>
#include <cstring>
#include "RestartWhy.h"

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

static void testNotes() {
  bool kept = true;
  for (uint8_t i = uint8_t(RestartWhy::Button); i < kRestartWhyCount; ++i)
    kept = kept && restartFromNote(restartNote(RestartWhy(i))) == RestartWhy(i);
  check("every planned reason comes back from its note", kept);

  bool refused = true;
  for (uint8_t i = 0; i < uint8_t(RestartWhy::Button); ++i)
    refused = refused && restartFromNote(restartNote(RestartWhy(i))) == RestartWhy::Restart;
  check("a note never tells of a crash or of the power", refused);

  const uint32_t update = restartNote(RestartWhy::Update);
  bool damaged = restartFromNote(0) == RestartWhy::Restart &&
                 restartFromNote(UINT32_MAX) == RestartWhy::Restart &&
                 restartFromNote(restartNote(RestartWhy(kRestartWhyCount))) == RestartWhy::Restart;
  for (int bit = 0; bit < 32; ++bit)
    damaged = damaged && restartFromNote(update ^ (1u << bit)) == RestartWhy::Restart;
  check("random or damaged memory is not taken for a note", damaged);
}

static void testReasons() {
  const uint32_t update = restartNote(RestartWhy::Update);
  check("a planned restart gives its own reason",
        restartWhy(RestartWhy::Restart, false, update) == RestartWhy::Update);
  check("without a note it is just a restart (update from an older firmware)",
        restartWhy(RestartWhy::Restart, false, 0) == RestartWhy::Restart);
  check("a software restart that left a crash record is a crash",
        restartWhy(RestartWhy::Restart, true, 0) == RestartWhy::Crash &&
            restartWhy(RestartWhy::Restart, true, update) == RestartWhy::Crash);
  check("what the chip knows for sure is not changed by an old note",
        restartWhy(RestartWhy::Power, false, update) == RestartWhy::Power &&
            restartWhy(RestartWhy::Frozen, true, update) == RestartWhy::Frozen &&
            restartWhy(RestartWhy::LowPower, false, update) == RestartWhy::LowPower);
}

static void testNames() {
  bool named = true;
  for (uint8_t i = 0; i < kRestartWhyCount; ++i) {
    const char* name = restartName(RestartWhy(i));
    named = named && name[0];
    for (uint8_t j = 0; j < i; ++j) named = named && std::strcmp(name, restartName(RestartWhy(j)));
  }
  check("every reason has a name of its own", named);
  check("the names stand in the order of the reasons",
        !std::strcmp(restartName(RestartWhy::Restart), "restart") &&
            !std::strcmp(restartName(RestartWhy::Button), "button") &&
            !std::strcmp(restartName(RestartWhy::AfterCrash), "after-crash") &&
            !std::strcmp(restartName(RestartWhy::WifiStuck), "wifi-stuck"));
}

int main() {
  testNotes();
  testReasons();
  testNames();
  std::printf("%s\n", failed ? "FAILED" : "PASS: restart reasons");
  return failed ? 1 : 0;
}
