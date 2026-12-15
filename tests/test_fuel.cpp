// Fuel prices screen: the file reader and the age rules (src/MiniFuel.h).
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_fuel.cpp
#include <ArduinoJson.h>
#include <cstdio>
#include <fstream>
#include <sstream>
#include "MiniFuel.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// The clock of the checks: one hour after the file below was made.
constexpr int64_t kNow = 1797260000 + 3600;

static bool parse(const char* body, FuelPrices& out) {
  JsonDocument doc;
  if (deserializeJson(doc, body)) return false;
  return parseFuel(doc.as<JsonVariantConst>(), kNow, out);
}

static void testParse() {
  FuelPrices fuel;
  // A file as tools/fuel_prices.py writes it, with a chain the panel does
  // not know ("brsm") and one without gas ("klo").
  check("a file of the collector is read",
        parse("{\"n\":{\"brsm\":{\"a95\":7000,\"t\":1797260000},"
              "\"klo\":{\"a95\":7970,\"dp\":9170,\"t\":1797250000},"
              "\"wog\":{\"a95\":8190,\"dp\":9490,\"lpg\":5990,\"t\":1797260000}},"
              "\"t\":1797260000,\"v\":1}", fuel) &&
        fuel.at == 1797260000u && fuel.price[0][0] == 8190 &&
        fuel.price[0][1] == 9490 && fuel.price[0][2] == 5990 &&
        fuel.price[2][0] == 7970 && fuel.price[2][2] == 0 && fuel.price[1][0] == 0 &&
        fuel.chainAt[0] == 1797260000u && fuel.chainAt[2] == 1797250000u &&
        fuel.chainAt[1] == 0);
  check("two chains are known, one of the chosen WOG and OKKO",
        fuelChainsKnown(fuel) == 2 && fuelChainsKnown(fuel, 3) == 1);
  FuelPrices kept;
  kept.at = 77;
  check("another format is refused, the old prices stay",
        !parse("{\"v\":2,\"t\":1797260000,\"n\":{\"wog\":{\"a95\":8190}}}", kept) &&
        !parse("{\"t\":1797260000,\"n\":{\"wog\":{\"a95\":8190}}}", kept) &&
        kept.at == 77);
  check("a file without a time, or made later than tomorrow, is refused",
        !parse("{\"v\":1,\"n\":{\"wog\":{\"a95\":8190}}}", kept) &&
        !parse("{\"v\":1,\"t\":0,\"n\":{\"wog\":{\"a95\":8190}}}", kept) &&
        !parse("{\"v\":1,\"t\":1797500000,\"n\":{\"wog\":{\"a95\":8190}}}", kept));
  check("a file without usable prices is refused",
        !parse("{\"v\":1,\"t\":1797260000,\"n\":{}}", kept) &&
        !parse("{\"v\":1,\"t\":1797260000,\"n\":{\"brsm\":{\"a95\":7000}}}", kept) &&
        !parse("{\"v\":1,\"t\":1797260000,\"n\":{\"wog\":{\"a95\":\"81.90\"}}}", kept) &&
        !parse("{\"v\":1,\"t\":1797260000,\"n\":[1,2]}", kept) && !parse("[]", kept));
  check("a price that cannot be real is skipped, the others stay",
        parse("{\"v\":1,\"t\":1797260000,\"n\":{\"okko\":{\"a95\":499,\"dp\":20001,"
              "\"lpg\":-5,\"t\":1797260000},\"bvs\":{\"a95\":81.9,\"dp\":9390,"
              "\"t\":1797260000}}}", fuel) &&
        fuel.price[1][0] == 0 && fuel.price[1][1] == 0 && fuel.price[1][2] == 0 &&
        fuel.price[3][0] == 0 && fuel.price[3][1] == 9390 && fuel.price[0][0] == 0);
}

// tests/fuel_sample.json is what the collector wrote on 14 December 2026
// from the real sites (BVS was not read that day). The checks start in
// the top folder of the project.
static void testRealFile() {
  std::ifstream in("tests/fuel_sample.json");
  std::stringstream body;
  body << in.rdbuf();
  FuelPrices fuel;
  check("a real file of the collector is read",
        parse(body.str().c_str(), fuel) && fuel.at == 1797262400u &&
        fuelChainsKnown(fuel) == 5 && fuel.price[1][1] == 9490 &&
        fuel.price[4][2] == 5750 && fuel.price[5][0] == 7890 && fuel.price[3][0] == 0);
}

static void testAge() {
  const uint32_t at = 1797260000u;
  check("fresh for 36 hours, also when the panel's clock is a little behind",
        fuelAge(at - 600, at) == RatesAge::Fresh && fuelAge(at, at) == RatesAge::Fresh &&
        fuelAge(int64_t(at) + 36 * 3600 - 1, at) == RatesAge::Fresh);
  check("old from 36 hours to a week",
        fuelAge(int64_t(at) + 36 * 3600, at) == RatesAge::Stale &&
        fuelAge(int64_t(at) + 7 * 86400 - 1, at) == RatesAge::Stale);
  check("hidden after a week", fuelAge(int64_t(at) + 7 * 86400, at) == RatesAge::Expired);
}

// Each chain keeps the time it was really read: the collector keeps the
// prices of a chain it could not read for a day (review finding F01).
static void testChainTimes() {
  const uint32_t file = 1797260000u;
  FuelPrices fuel;
  // The file is 20 hours old; WOG in it was read 23 hours before the file.
  check("a kept chain is older than the file",
        parse("{\"v\":1,\"t\":1797260000,\"n\":{"
              "\"wog\":{\"a95\":5500,\"t\":1797177200},"
              "\"okko\":{\"a95\":8190,\"t\":1797260000}}}", fuel) &&
        fuel.chainAt[0] == 1797177200u && fuel.chainAt[1] == file);
  const int64_t later = int64_t(file) + 20 * 3600;
  check("43 hours old WOG is grey beside 20 hours old OKKO",
        fuelAge(later, fuel.at) == RatesAge::Fresh &&
        fuelChainAge(fuel, 0, later) == RatesAge::Stale &&
        fuelChainAge(fuel, 1, later) == RatesAge::Fresh);
  check("a chain without prices is hidden",
        fuelChainAge(fuel, 2, later) == RatesAge::Expired);
  check("a chain read a week ago is hidden while the file is still shown",
        fuelChainAge(fuel, 0, int64_t(1797177200) + 7 * 86400) == RatesAge::Expired &&
        fuelAge(int64_t(1797177200) + 7 * 86400, fuel.at) == RatesAge::Stale);
  // A chain without a usable time of its own is skipped; the others stay.
  for (const char* bad : {"", ",\"t\":0", ",\"t\":\"1797260000\"", ",\"t\":-5",
                          ",\"t\":1797260001", ",\"t\":1796655200", ",\"t\":null"}) {
    char body[200];
    std::snprintf(body, sizeof(body),
                  "{\"v\":1,\"t\":1797260000,\"n\":{\"wog\":{\"a95\":8190%s},"
                  "\"okko\":{\"a95\":8000,\"t\":1797260000}}}", bad);
    FuelPrices one;
    const bool ok = parse(body, one) && one.price[0][0] == 0 && one.chainAt[0] == 0 &&
                    one.price[1][0] == 8000;
    std::printf("  chain time case: %s\n", bad[0] ? bad + 1 : "(none)");
    check("a chain with a missing, future or bad time is skipped", ok);
  }
  check("a file whose only chain has no time is refused",
        !parse("{\"v\":1,\"t\":1797260000,\"n\":{\"wog\":{\"a95\":8190}}}", fuel) &&
        fuel.chainAt[0] == 1797177200u);
}

static void testChoice() {
  check("one to four chains of the list can be chosen",
        validFuelList(1) && validFuelList(kFuelDefault) && validFuelList(32 | 16 | 8 | 1));
  check("none, five, or an unknown chain cannot",
        !validFuelList(0) && !validFuelList(31) && !validFuelList(64) && !validFuelList(-1));
  check("the list of a new panel is a usable choice", validFuelList(kFuelDefault));
}

int main() {
  testParse();
  testRealFile();
  testAge();
  testChainTimes();
  testChoice();
  std::printf(failed ? "%d checks FAILED\n" : "all checks passed\n", failed);
  return failed ? 1 : 0;
}
