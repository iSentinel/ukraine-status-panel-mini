// When the panel restarts after a save of the settings
// (saveNeedsRestart() in src/MiniNetworkIdentity.h, issue 398).
//
// Build and run from the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_save_restart.cpp -o /tmp/test_save_restart
//   /tmp/test_save_restart
#include <cassert>
#include <cstdio>
#include <string>

#include "MiniNetworkIdentity.h"

using uspmini::sameNetworkIdentity;
using uspmini::saveNeedsRestart;

// The fields of Settings that the check reads.
struct Network {
  std::string ssid, pass;
};
struct Saved {
  Network wifi[4];
  unsigned char wifiCount = 0;
  std::string hostname, apSsid, apPass;
};

static Saved home() {
  Saved s;
  s.wifi[0] = {"Home", "password"};
  s.wifiCount = 1;
  s.hostname = "panel";
  s.apSsid = "USP-Setup";
  return s;
}

// "Save & connect" pressed with these settings before and after.
static bool pressed(const Saved& before, const Saved& after, bool setupMode) {
  return saveNeedsRestart(!sameNetworkIdentity(before, after), true, setupMode,
                          after.wifiCount);
}

int main() {
  const Saved same = home();
  assert(pressed(same, same, true));     // setup mode: always the restart it promises
  assert(!pressed(same, same, false));   // connected already: nothing to do

  Saved other = home();
  other.wifi[0].pass = "new-password";
  assert(pressed(same, other, true));
  assert(pressed(same, other, false));

  // No saved network: a restart would only open the setup mode again.
  const Saved empty;
  assert(!pressed(empty, empty, true));

  // Any other save in setup mode (brightness, screens) does not restart.
  assert(!saveNeedsRestart(false, false, true, 1));
  // A changed network does, whoever saved it, as before.
  assert(saveNeedsRestart(true, false, true, 1));
  assert(saveNeedsRestart(true, false, false, 0));
  std::puts("Restart after a save: PASS");
}
