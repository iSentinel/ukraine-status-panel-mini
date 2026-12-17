#pragma once
// Fuel prices in GET /api/status, for the generator cost calculator of the
// settings page (docs/FUEL_PRICES.md, "Cost of running a generator").
//
// The page cannot read the prices from the screen, so the panel adds the
// ones it has to its status reply, in the same units as the file it
// downloads (whole kopecks per litre):
//   ,"miniFuelPrices":{"wog":{"old":false,"a95":8190,"dp":9490,"lpg":5990}}
// Rules, the same as on the fuel screen (MiniFuel.h):
//   - a chain whose prices are older than a week is left out;
//   - "old" is true for a chain older than 36 hours (grey on the screen);
//   - a fuel the chain has no price for is left out, never sent as 0.
// The panel's own clock decides the age, so the page and the screen agree
// even when the computer's clock is wrong.
//
// Size: at most six chains, 360 bytes in all at the largest prices (the
// test allows 400), written straight to the client in small pieces
// (JsonStream.h); nothing is kept in memory.
#include "JsonStream.h"
#include "MiniFuel.h"

namespace uspmini {
// Write one chain: `"wog":{"old":false,"a95":8190,...}`. `first` is false
// when another chain was written before it, so a comma goes first.
template <class Out>
void writeFuelChain(Out& out, const FuelPrices& prices, int chain, bool old, bool first) {
  if (!first) smalltv::jsonout::raw(out, PSTR(","));
  smalltv::jsonout::text(out, kFuelChainList[chain].key);
  smalltv::jsonout::raw(out, old ? PSTR(":{\"old\":true") : PSTR(":{\"old\":false"));
  for (int kind = 0; kind < kFuelKinds; kind++) {
    const uint16_t kopecks = prices.price[chain][kind];
    if (!kopecks) continue;   // no price: the key is left out
    // The fuel names ("a95", "dp", "lpg") are kept in RAM, not in flash.
    smalltv::jsonout::raw(out, PSTR(","));
    smalltv::jsonout::text(out, kFuelKeys[kind]);
    smalltv::jsonout::raw(out, PSTR(":"));
    smalltv::jsonout::value(out, unsigned(kopecks));
  }
  smalltv::jsonout::raw(out, PSTR("}"));
}

// Write `,"miniFuelPrices":{...}` with every chain that still has prices
// at the time `now` (Unix seconds, the panel's clock). An empty object
// when no chain has any. The average of Ukraine is not a chain and is
// never written here (only the rows of kFuelChainMask).
template <class Out>
void writeFuelPrices(Out& out, const FuelPrices& prices, int64_t now) {
  smalltv::jsonout::raw(out, PSTR(",\"miniFuelPrices\":{"));
  bool first = true;
  for (int chain = 0; chain < kFuelChains; chain++) {
    if (chain == kFuelAverage) continue;   // not a chain (no such row without it)
    const RatesAge age = fuelChainAge(prices, chain, now);
    if (age == RatesAge::Expired) continue;   // older than a week: hidden
    writeFuelChain(out, prices, chain, age == RatesAge::Stale, first);
    first = false;
  }
  smalltv::jsonout::raw(out, PSTR("}"));
}
}  // namespace uspmini
