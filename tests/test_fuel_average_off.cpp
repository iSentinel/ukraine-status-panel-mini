// A build without the row "Average" of the fuel screen
// (-D USP_MINI_FUEL_AVERAGE=0, a build option: docs/BUILD.md; the full
// SDC2 and C2 builds with Shelly used it until PR 97 stopped making
// them). It must:
// - ask only for the file of the chains;
// - keep every saved choice, the row "Average" too, so that a backup moves
//   between builds with and without the row and nothing is lost;
// - show only the rows it can, and the default chains when "Average" was
//   the only choice.
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_fuel_average_off.cpp
#define USP_MINI_FUEL_AVERAGE 0   // the build option under test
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
  // The panel's sequence in a build with one file (MiniClient::setFuel
  // and serviceFuel): the screen is switched off and on again, so the
  // time of the prices is 0 and MiniClient::fuel() gives nothing (the
  // only way the screen and /api/status reach the prices), while the old
  // rows stay in memory. A failed file changes nothing; the next good
  // file starts from empty rows, so an old price of a chain missing from
  // it never comes back.
  FuelPrices kept;
  kept.price[0][0] = 5000;   // WOG from the file before the switch
  kept.chainAt[0] = 1797200000;
  kept.at = 0;               // set by MiniClient::fuelNewest() on the switch
  JsonDocument bad;
  deserializeJson(bad, "{\"v\":2,\"t\":1797262000,\"n\":{}}");
  check("a failed file after the switch leaves the time at 0",
        !parseFuel(bad.as<JsonVariantConst>(), 1797262000, kept) && kept.at == 0);
  check("a good file without WOG does not bring back its old price",
        parseFuel(doc.as<JsonVariantConst>(), 1797262000, kept) &&
            kept.at == 1797262000 && kept.price[0][0] == 0 && kept.chainAt[0] == 0 &&
            kept.price[1][0] == 6199);
  std::printf(failed ? "%d checks FAILED\n" : "all checks passed\n", failed);
  return failed ? 1 : 0;
}
