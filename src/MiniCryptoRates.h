#pragma once
// Crypto prices in US dollars for the crypto screen (source: Kraken).
//
// A build with -D USP_MINI_CRYPTO=0 has no crypto screen and asks for
// nothing. The chosen coins are still kept in its settings, so an update
// can move between builds without losing them. The screen does not need
// the currency screen: each of the two can be left out alone.
#ifndef USP_MINI_CRYPTO
#define USP_MINI_CRYPTO 1
#endif

#include "MiniCurrency.h"
#include "MiniFlashText.h"   // USP_SNPRINTF(): format texts stay in flash
#include "MiniCoinCatalog.h"

namespace uspmini {

constexpr uint32_t kTickerPeriodMs = 5UL * 60 * 1000;
constexpr uint32_t kTickerMaxAgeSec = 60;

// Three selected prices, in catalog order. Two decimal places for >=1 USD,
// eight below 1 USD. The mask identifies exactly which slots are valid.
struct CryptoRates {
  uint32_t mask=kAllCoins;
  uint32_t units[kCoinSlots]{};
  uint8_t decimals[kCoinSlots]{2,2,2};
};

inline bool validCoinList(JsonVariantConst value) {
  return value.isUnbound() || (value.is<uint32_t>() &&
                              validCoinMask(value.as<uint32_t>()));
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

// Preserve sub-cent quotes without floating point or per-coin heap storage.
inline bool parseCoinUsd(const char* text,uint32_t& units,uint8_t& decimals) {
  if(!text||!*text)return false;
  const char* p=text;
  while(*p=='0')++p;
  if(p==text||*p!='.'){
    uint32_t cents;
    if(!parseUsd(text,cents))return false;
    units=cents;decimals=2;return true;
  }
  ++p;
  if(!*p)return false;
  uint32_t value=0;uint8_t digits=0;
  for(;*p;++p){
    if(*p<'0'||*p>'9')return false;
    if(digits<8)value=value*10+(*p-'0');
    else if(digits==8&&*p>='5')++value;
    if(digits<9)++digits;
  }
  while(digits<8){value*=10;++digits;}
  if(!value)return false;
  units=value;decimals=8;return true;
}

inline bool parseTicker(JsonVariantConst doc, CryptoRates& out) {
  const auto errors=doc[USP_KEY("error")].as<JsonArrayConst>();
  if(errors.isNull()||errors.size()||!doc[USP_KEY("result")].is<JsonObjectConst>()||
     !validCoinMask(out.mask))return false;
  CryptoRates next;next.mask=out.mask;
  for(uint8_t i=0;i<kCoinCount;++i){
    const int slot=coinSlot(next.mask,i);
    if(slot<0)continue;
    const auto coin=coinAt(i);
    const auto last=doc[USP_KEY("result")][static_cast<const char*>(coin.key)][USP_KEY("c")][0];
    if(!last.is<const char*>()||
       !parseCoinUsd(last.as<const char*>(),next.units[slot],next.decimals[slot]))return false;
  }
  out=next;return true;
}

// Prices that came are never taken off the screen for their age: after
// three missed updates they are shown as old (owner's choice of
// 2026-12-23). RatesAge::Expired only means that no prices came yet.
inline RatesAge tickerAge(uint32_t elapsed) {
  return elapsed >= 3 * kTickerPeriodMs ? RatesAge::Stale : RatesAge::Fresh;
}

inline void formatUsd(uint32_t cents, char (&out)[12]) {
  USP_SNPRINTF(out, sizeof(out), "%lu.%02lu", (unsigned long)(cents / 100),
           (unsigned long)(cents % 100));
}

inline void formatCoinUsd(const CryptoRates& rates,uint8_t slot,char (&out)[12]) {
  if(slot>=kCoinSlots){strcpy(out,"-");return;}
  const uint32_t units=rates.units[slot];
  if(rates.decimals[slot]==2){formatUsd(units,out);return;}
  USP_SNPRINTF(out,sizeof(out),"%lu.%08lu",(unsigned long)(units/100000000UL),
           (unsigned long)(units%100000000UL));
  size_t n=strlen(out);
  while(n>4&&out[n-1]=='0')out[--n]=0;
}

}  // namespace uspmini
