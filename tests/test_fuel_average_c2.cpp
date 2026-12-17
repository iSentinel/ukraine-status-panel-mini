// The C2 build without Shelly has room for the row "Average" of the fuel
// screen; only the full SDC2 and C2 builds go without it (src/MiniFuel.h,
// tests/test_fuel_average_sdc2.cpp).
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_fuel_average_c2.cpp
#define USP_BOARD_C2 1     // as -D USP_BOARD_C2 in platformio.ini
#define USP_MINI_SHELLY 0  // as in [env:usp_mini_c2_noshelly]
#include <ArduinoJson.h>
#include <cstdio>
#include "MiniFuel.h"

using namespace uspmini;

static_assert(USP_MINI_FUEL_AVERAGE == 1, "C2 without Shelly keeps the average row");

int main() {
  const bool ok = kFuelFileCount == 2 && kFuelFiles[1].mask == kFuelAverageMask &&
                  validFuelList(64 | 1);
  std::printf("%s: C2 without Shelly keeps the average row\n", ok ? "ok" : "FAILED");
  return ok ? 0 : 1;
}
