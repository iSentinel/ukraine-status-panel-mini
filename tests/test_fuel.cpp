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
        fuel.price[2][0] == 7970 && fuel.price[2][2] == 0 && fuel.price[1][0] == 0);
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
              "\"lpg\":-5},\"bvs\":{\"a95\":81.9,\"dp\":9390}}}", fuel) &&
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
  testChoice();
  std::printf(failed ? "%d checks FAILED\n" : "all checks passed\n", failed);
  return failed ? 1 : 0;
}
