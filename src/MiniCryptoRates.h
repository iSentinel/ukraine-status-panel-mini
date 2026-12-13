#pragma once

#include "MiniCurrency.h"

namespace uspmini {

// Kraken's spot ticker returns the last closed trade in c[0] as decimal text.
constexpr char kTickerUrl[] =
    "https://api.kraken.com/0/public/Ticker?pair=XBTUSD,ETHUSD,SOLUSD";
constexpr const char* kCoinCodes[] = {"BTC", "ETH", "SOL"};
constexpr const char* kTickerKeys[] = {"XXBTZUSD", "XETHZUSD", "SOLUSD"};
constexpr uint8_t kCoinCount = 3;
constexpr uint8_t kAllCoins = (1u << kCoinCount) - 1;
constexpr uint32_t kTickerPeriodMs = 5UL * 60 * 1000;
constexpr uint32_t kTickerMaxAgeSec = 60;

struct CryptoRates {
  uint32_t cents[kCoinCount]{};
};

inline bool validCoinList(JsonVariantConst value) {
  return value.isUnbound() || (value.is<uint8_t>() && value.as<uint8_t>() > 0 &&
                              value.as<uint8_t>() <= kAllCoins);
}

// Avoid losing cents on BTC when ArduinoJson is compiled for 32-bit floats.
inline bool parseUsd(const char* text, uint32_t& result) {
  if (!text || *text < '0' || *text > '9') return false;
  uint32_t dollars = 0;
  while (*text >= '0' && *text <= '9') {
    if (dollars >= 1000000) return false;
    dollars = dollars * 10 + (*text++ - '0');
  }
  uint32_t cents = dollars * 100;
  if (*text == '.') {
    ++text;
    if (!*text) return false;
    for (unsigned i = 0; *text; ++i, ++text) {
      if (*text < '0' || *text > '9') return false;
      if (i == 0) cents += 10 * (*text - '0');
      if (i == 1) cents += *text - '0';
      if (i == 2 && *text >= '5') ++cents;
    }
  }
  if (*text || cents == 0 || cents >= 1000000000UL) return false;
  result = cents;
  return true;
}

inline bool parseTicker(JsonVariantConst doc, CryptoRates& out) {
  const auto errors = doc["error"].as<JsonArrayConst>();
  if (errors.isNull() || errors.size() || !doc["result"].is<JsonObjectConst>()) return false;
  CryptoRates next;
  for (uint8_t i = 0; i < kCoinCount; ++i) {
    const auto last = doc["result"][kTickerKeys[i]]["c"][0];
    if (!last.is<const char*>() || !parseUsd(last.as<const char*>(), next.cents[i])) return false;
  }
  out = next;
  return true;
}

inline RatesAge tickerAge(uint32_t elapsed) {
  if (elapsed >= 12 * kTickerPeriodMs) return RatesAge::Expired;
  if (elapsed >= 3 * kTickerPeriodMs) return RatesAge::Stale;
  return RatesAge::Fresh;
}

inline void formatUsd(uint32_t cents, char (&out)[12]) {
  snprintf(out, sizeof(out), "%lu.%02lu", (unsigned long)(cents / 100),
           (unsigned long)(cents % 100));
}

}  // namespace uspmini
