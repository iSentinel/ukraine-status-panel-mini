// The full SDC2 build (with Shelly) has the fuel screen without the row
// "Average": no room in its 1.5 MB slot (src/MiniFuel.h, owner's choice
// of 17.12.2026). The same holds for C2; tests/test_fuel_average_c2.cpp
// checks that a build without Shelly keeps the row.
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_fuel_average_sdc2.cpp
#define USP_BOARD_SDC2 1   // as -D USP_BOARD_SDC2 in platformio.ini
#include <ArduinoJson.h>
#include <cstdio>
#include "MiniFuel.h"

using namespace uspmini;

static_assert(USP_MINI_FUEL_AVERAGE == 0, "the full SDC2 build has no average row");

int main() {
  // Only the file of the chains is asked, and the row cannot be chosen.
  const bool ok = kFuelFileCount == 1 && kFuelFiles[0].mask == kFuelChainMask &&
                  !validFuelList(64) && !validFuelList(64 | 1) && validFuelList(15);
  std::printf("%s: the full SDC2 build has no average row\n", ok ? "ok" : "FAILED");
  return ok ? 0 : 1;
}
