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
#if USP_MINI_FUEL_AVERAGE
// Stream the average feed's own evidence: no copy of the error text,
// price rows or extra JSON document. The legacy aggregated status and
// miniFuelPrices keep their previous meaning.
template <class Out>
void writeFuelAverageReceipt(Out& out, const FuelAverageReceipt& r,
                             int64_t now, bool clockReady) {
  smalltv::jsonout::raw(out, PSTR(",\"miniFuelAverageReceipt\":{\"selected\":"));
  smalltv::jsonout::raw(out, r.selected ? PSTR("true") : PSTR("false"));
  smalltv::jsonout::raw(out, PSTR(",\"tried\":"));
  smalltv::jsonout::raw(out, r.tried ? PSTR("true") : PSTR("false"));
  smalltv::jsonout::raw(out, PSTR(",\"lastOk\":"));
  smalltv::jsonout::raw(out, r.lastOk ? PSTR("true") : PSTR("false"));
  smalltv::jsonout::raw(out, PSTR(",\"http\":"));
  smalltv::jsonout::value(out, int(r.http));
  smalltv::jsonout::raw(out, PSTR(",\"fileTime\":"));
  smalltv::jsonout::number(out, r.fileAt);
  smalltv::jsonout::raw(out, PSTR(",\"dataTime\":"));
  smalltv::jsonout::number(out, r.dataAt);
  smalltv::jsonout::raw(out, PSTR(",\"age\":"));
  if (!r.selected) smalltv::jsonout::raw(out, PSTR("\"disabled\""));
  else if (!r.dataAt) smalltv::jsonout::raw(out, PSTR("\"missing\""));
  else if (!clockReady) smalltv::jsonout::raw(out, PSTR("\"unknown\""));
  else {
    switch (fuelAge(now, r.dataAt)) {
      case RatesAge::Fresh: smalltv::jsonout::raw(out, PSTR("\"fresh\"")); break;
      case RatesAge::Stale: smalltv::jsonout::raw(out, PSTR("\"stale\"")); break;
      default: smalltv::jsonout::raw(out, PSTR("\"expired\"")); break;
    }
  }
  smalltv::jsonout::raw(out, PSTR("}"));
}
#endif
}  // namespace uspmini
