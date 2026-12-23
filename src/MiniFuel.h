#pragma once
// Fuel prices screen (optional, off by default; docs/FUEL_PRICES.md).
//
// The screen shows what a litre of petrol A-95, diesel and gas costs at up
// to four filling station chains. The panel does not read the sites of
// the chains: a job on GitHub collects the prices into one small file
// (tools/fuel_prices.py) and the panel downloads that file about every
// three hours. The file looks like this:
//   {"v":1,"t":1797260000,"n":{"wog":{"t":1797260000,"a95":8190,"dp":9490,
//   "lpg":5990}}}
// "t" is the Unix time of the collection, "n.<chain>.t" the time that
// chain was really read (it can be up to a day older); prices are whole
// kopecks.
//
// A second file, in the same shape, holds the average prices of all
// Ukraine (tools/fuel_average.py, open data of AZS24 under CC BY 4.0):
//   {"v":1,"t":1797480000,"n":{"ua":{"t":1797465600,"a95":8165,...}}}
// Here the "t" of "ua" is the start (00:00 UTC) of the day of the data.
// An average over all stations is not the price of a chain, so it is
// never mixed into the file of the chains. The panel downloads it only
// when the row "Average" is chosen, and shows it as one more row.
//
// A build with -D USP_MINI_FUEL=0 has no fuel screen and asks for nothing.
// A build with -D USP_MINI_FUEL_AVERAGE=0 has the screen without the row
// "Average": it never asks for the second file and does not show the row
// (every build without the fuel screen sets it too; docs/BUILD.md). The
// setting still keeps the row when it was chosen, so a backup moves
// between builds without losing it.
#include <ArduinoJson.h>
#include <stdint.h>
#include "MiniCurrency.h"   // RatesAge
#include "MiniFlashText.h"  // USP_FLASH: the file addresses stay in flash

#ifndef USP_MINI_FUEL
#define USP_MINI_FUEL 1
#endif
#ifndef USP_MINI_FUEL_AVERAGE
#define USP_MINI_FUEL_AVERAGE 1
#endif
// Where the file is. A fork that collects its own file names its address
// here or with -D USP_FUEL_URL=... in the build flags.
#ifndef USP_FUEL_URL
#define USP_FUEL_URL "https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/fuel-data/fuel.json"
#endif
// The file of the average prices, on the same branch as the file above.
#ifndef USP_FUEL_AVERAGE_URL
#define USP_FUEL_AVERAGE_URL "https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/fuel-data/fuel-average.json"
#endif

namespace uspmini {
// The address stays in flash: it is read only by the request (MiniClient).
constexpr char kFuelUrl[] USP_FLASH = USP_FUEL_URL;
constexpr uint32_t kFuelPollMs = 3UL * 3600 * 1000;   // ask every 3 hours
// GitHub keeps a copy of the file for some minutes; the collector writes a
// new one every four hours, so a copy up to 10 minutes old is still good.
constexpr uint32_t kFuelMaxAgeSec = 600;
// Prices are shown as old after 36 hours. They stay on the screen however
// old they get (owner's choice of 2026-12-23). A file may not bring a
// price of a chain that is more than a week older than the file itself
// (validFuelChainTime()).
constexpr uint32_t kFuelFreshSec = 36UL * 3600;
constexpr uint32_t kFuelKeepSec = 7UL * 86400;
// A price outside 5..200 UAH is a mistake (the collector's own limits).
constexpr uint16_t kFuelMinKopecks = 500, kFuelMaxKopecks = 20000;

// Rows of the "miniFuel" setting: six chains and, last, the average of
// Ukraine. A build without the average knows only the six chains: its
// tables have no room for the seventh row, but its setting keeps the bit.
constexpr int kFuelSettingRows = 7;
constexpr int kFuelChains = USP_MINI_FUEL_AVERAGE ? 7 : 6;   // rows this build knows
constexpr int kFuelAverage = 6;   // the row of the average prices
constexpr int kFuelKinds = 3;    // petrol A-95, diesel, gas
constexpr int kFuelRows = 4;     // rows that fit on the screen

// One chain: its name in the file and the name shown on the screen. The
// place in this list is the chain's bit in the "miniFuel" setting, so new
// chains go to the end. The last row is the average of Ukraine ("ua" in
// its own file); the screen shows a translated name for it in place of
// "UA".
struct FuelChain {
  const char* key;
  const char* title;
};
// "inline": one copy for the whole firmware, not one in every source file
// that includes this header (each copy takes RAM on the ESP8266).
inline constexpr FuelChain kFuelChainList[kFuelChains] = {
    {"wog", "WOG"},       {"okko", "OKKO"},       {"klo", "KLO"},
    {"bvs", "BVS"},       {"marshal", "Marshal"}, {"autotrans", "Autotrans"},
#if USP_MINI_FUEL_AVERAGE
    {"ua", "UA"},
#endif
};
// The fuels, in the order of the columns of the screen.
// One copy for the whole firmware, as kFuelChainList.
inline constexpr const char* kFuelKeys[kFuelKinds] = {"a95", "dp", "lpg"};

constexpr uint8_t kFuelAll = (1u << kFuelSettingRows) - 1;   // every bit of the setting
constexpr uint8_t kFuelDefault = 15;   // WOG, OKKO, KLO, BVS
constexpr uint8_t kFuelAverageMask = 1u << kFuelAverage;
constexpr uint8_t kFuelChainMask = kFuelAll & ~kFuelAverageMask;
// The rows this build can show.
constexpr uint8_t kFuelChoosable = USP_MINI_FUEL_AVERAGE ? kFuelAll : kFuelChainMask;

// The files the panel downloads, and the rows each of them fills. A file
// is asked only while at least one of its rows is chosen.
struct FuelFile {
  const char* url;
  uint8_t mask;   // rows of the file, as bits of the "miniFuel" setting
};
#if USP_MINI_FUEL_AVERAGE
constexpr char kFuelAverageUrl[] USP_FLASH = USP_FUEL_AVERAGE_URL;
constexpr int kFuelFileCount = 2;
constexpr FuelFile kFuelFiles[kFuelFileCount] = {
    {kFuelUrl, kFuelChainMask}, {kFuelAverageUrl, kFuelAverageMask}};
#else
constexpr int kFuelFileCount = 1;
constexpr FuelFile kFuelFiles[kFuelFileCount] = {{kFuelUrl, kFuelChainMask}};
#endif

// True for a choice that can be kept in the settings: at least one row, at
// most four (the rows of the screen), and only rows of the list. A row
// this build cannot show is still a valid choice (see shownFuelList).
constexpr bool validFuelList(int value) {
  if (value <= 0 || value > kFuelAll) return false;
  int chosen = 0;
  for (int i = 0; i < kFuelSettingRows; i++) chosen += (value >> i) & 1;
  return chosen <= kFuelRows;
}

// The rows this build shows and downloads for the saved choice `list`:
// rows it cannot show are left out (they stay in the setting). When none
// is left (only "Average" chosen on a build without it), the default
// chains are shown.
constexpr uint8_t shownFuelList(uint8_t list) {
  return (list & kFuelChoosable) ? uint8_t(list & kFuelChoosable) : kFuelDefault;
}

#if USP_MINI_FUEL_AVERAGE
// Snapshot of the average file's own request (not the combined fuel
// status). Constructed only for the status reply; no persistent counters.
struct FuelAverageReceipt {
  bool selected;
  bool tried;
  bool lastOk;
  int16_t http;
  uint32_t fileAt;
  uint32_t dataAt;
};
#endif

struct FuelPrices {
  uint32_t at = 0;                                // when the file was made
  // When each chain was really read. The collector keeps the prices of a
  // chain it cannot read for a day, so a chain can be older than the file.
  uint32_t chainAt[kFuelChains] = {};             // 0: no prices of the chain
  uint16_t price[kFuelChains][kFuelKinds] = {};   // kopecks; 0: no price
};

// How old the prices are by the panel's clock (`now`, Unix seconds).
inline RatesAge fuelAge(int64_t now, uint32_t at) {
  const int64_t age = now - int64_t(at);
  return age < int64_t(kFuelFreshSec) ? RatesAge::Fresh : RatesAge::Stale;
}

// How old the prices of one chain are; Expired when it has none.
inline RatesAge fuelChainAge(const FuelPrices& prices, int chain, int64_t now) {
  const uint32_t at = prices.chainAt[chain];
  return at ? fuelAge(now, at) : RatesAge::Expired;
}

// True for a usable time of reading a chain: set, not later than the file
// itself and not older than a week before it.
inline bool validFuelChainTime(JsonVariantConst value, uint32_t fileAt) {
  if (!value.is<uint32_t>()) return false;
  const uint32_t at = value.as<uint32_t>();
  return at && at <= fileAt && fileAt - at < kFuelKeepSec;
}

// Read the prices of one chain into `out`; returns how many were taken.
// Fuels the panel does not know and prices that cannot be real are skipped.
inline int parseFuelChain(JsonObjectConst prices, uint16_t (&out)[kFuelKinds]) {
  int found = 0;
  for (int kind = 0; kind < kFuelKinds; kind++) {
    const JsonVariantConst value = prices[kFuelKeys[kind]];
    if (!value.is<uint16_t>()) continue;
    const uint16_t kopecks = value.as<uint16_t>();
    if (kopecks < kFuelMinKopecks || kopecks > kFuelMaxKopecks) continue;
    out[kind] = kopecks;
    ++found;
  }
  return found;
}

// Forget the rows `mask` of `prices`, as if no file had filled them.
inline void forgetFuelRows(FuelPrices& prices, uint8_t mask) {
  for (int chain = 0; chain < kFuelChains; chain++) {
    if (!(mask & (1u << chain))) continue;
    prices.chainAt[chain] = 0;
    for (uint16_t& price : prices.price[chain]) price = 0;
  }
}

// Read one file into the rows `mask` of `out` (kFuelChainMask for the
// file of the chains, kFuelAverageMask for the file of the average). The
// other rows of `out` stay as they are; `out.at` becomes the time of this
// file. Rows and fuels the panel does not know are skipped, and so is a
// price that cannot be real. A row without a usable time of its own ("t",
// see validFuelChainTime) is skipped as a whole: its age is unknown.
// False (and `out` unchanged) for another format, a time of collection
// later than tomorrow, or no usable price at all.
inline bool parseFuel(JsonVariantConst root, int64_t now, FuelPrices& out,
                      uint8_t mask = kFuelChainMask) {
  const JsonVariantConst version = root[USP_KEY("v")], made = root[USP_KEY("t")];
  if (!version.is<int>() || version.as<int>() != 1 || !made.is<uint32_t>()) return false;
  const uint32_t at = made.as<uint32_t>();
  if (!at || int64_t(at) > now + 86400) return false;
  const auto chains = root[USP_KEY("n")].as<JsonObjectConst>();
  bool found = false;
  for (int chain = 0; chain < kFuelChains; chain++) {
    if (!(mask & (1u << chain))) continue;
    const auto prices = chains[kFuelChainList[chain].key].as<JsonObjectConst>();
    const JsonVariantConst stamp = prices[USP_KEY("t")];
    if (!validFuelChainTime(stamp, at)) continue;
    uint16_t row[kFuelKinds] = {};
    if (!parseFuelChain(prices, row)) continue;
    // A valid row guarantees success. Later invalid rows are skipped.
    // Until this point a rejected file must leave every old row intact.
    if (!found) {
      if (kFuelFileCount > 1) forgetFuelRows(out, mask);
      else out = FuelPrices{};
      out.at = at;
      found = true;
    }
    out.chainAt[chain] = stamp.as<uint32_t>();
    for (int kind = 0; kind < kFuelKinds; kind++) out.price[chain][kind] = row[kind];
  }
  return found;
}

// How many chains of the choice `list` have at least one price.
inline int fuelChainsKnown(const FuelPrices& prices, uint8_t list = kFuelAll) {
  int known = 0;
  for (int chain = 0; chain < kFuelChains; chain++) {
    if (!(list & (1u << chain))) continue;
    for (int kind = 0; kind < kFuelKinds; kind++)
      if (prices.price[chain][kind]) { ++known; break; }
  }
  return known;
}
}  // namespace uspmini
