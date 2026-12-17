// A build without the row "Average" of the fuel screen (the full SDC2 and
// C2 builds set -D USP_MINI_FUEL_AVERAGE=0 in platformio.ini, owner's
// choice of 17.12.2026). It must:
// - ask only for the file of the chains;
// - keep every saved choice, the row "Average" too, so that a backup moves
//   between builds with and without the row and nothing is lost;
// - show only the rows it can, and the default chains when "Average" was
//   the only choice.
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_fuel_average_off.cpp
#define USP_MINI_FUEL_AVERAGE 0   // as in [env:usp_mini_sdc2] and [env:usp_mini_c2]
#include <ArduinoJson.h>
#include <cstdio>
#include "MiniFuel.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

int main() {
  check("only the file of the chains is asked",
        kFuelFileCount == 1 && kFuelFiles[0].mask == kFuelChainMask);
  // The settings reader (Settings.cpp, readValid) keeps a value only when
  // validFuelList() accepts it: these must all survive a save, an import
  // and a restart on this build.
  check("saved choices with the average are kept",
        validFuelList(64) && validFuelList(64 | 1) && validFuelList(64 | 4 | 2 | 1));
  check("other limits are the same", !validFuelList(0) && !validFuelList(64 | 15) &&
                                         !validFuelList(128));
  check("the average row is not shown or asked",
        shownFuelList(64 | 1) == 1 && shownFuelList(64 | 4 | 2 | 1) == 7);
  check("only the average chosen: the default chains are shown",
        shownFuelList(64) == kFuelDefault);
  check("a choice of chains is shown as it is", shownFuelList(32 | 16) == (32 | 16));
  // The tables hold only the six chains, as before the average existed.
  check("the tables have no room for the average row",
        kFuelChains == 6 && sizeof(FuelPrices().chainAt) == 6 * sizeof(uint32_t));
  JsonDocument doc;
  deserializeJson(doc, "{\"v\":1,\"t\":1797262000,\"n\":{\"okko\":"
                       "{\"t\":1797262000,\"a95\":6199},\"ua\":"
                       "{\"t\":1797262000,\"a95\":8165}}}");
  FuelPrices fuel;
  fuel.price[0][0] = 5000;   // an old price of WOG, not in the new file
  check("the file of the chains is read, the average is skipped",
        parseFuel(doc.as<JsonVariantConst>(), 1797262000, fuel) &&
            fuel.price[1][0] == 6199 && fuel.price[0][0] == 0);
  std::printf(failed ? "%d checks FAILED\n" : "all checks passed\n", failed);
  return failed ? 1 : 0;
}
