#pragma once
#include <stdint.h>
#include <string.h>
#ifdef ARDUINO
#include <Arduino.h>
#endif

namespace uspmini {
// Bit assignments are persistent settings: append only. Keep the old
// BTC/ETH/SOL bits 1/2/4. Prices and HTTP replies are limited to three coins.
struct CoinEntry { char code[6], pair[9], key[10]; };
constexpr uint8_t kCoinCount=24, kCoinSlots=3;
constexpr uint32_t kAllCoins=7, kCoinMask=(1UL<<kCoinCount)-1;
static const CoinEntry kCoinCatalog[kCoinCount]
#ifdef ARDUINO
PROGMEM
#endif
={
  {"BTC","XBTUSD","XXBTZUSD"}, {"ETH","ETHUSD","XETHZUSD"},
  {"SOL","SOLUSD","SOLUSD"}, {"XRP","XRPUSD","XXRPZUSD"},
  {"ADA","ADAUSD","ADAUSD"}, {"DOGE","DOGEUSD","XDGUSD"},
  {"DOT","DOTUSD","DOTUSD"}, {"AVAX","AVAXUSD","AVAXUSD"},
  {"LINK","LINKUSD","LINKUSD"}, {"LTC","LTCUSD","XLTCZUSD"},
  {"BCH","BCHUSD","BCHUSD"}, {"UNI","UNIUSD","UNIUSD"},
  {"ATOM","ATOMUSD","ATOMUSD"}, {"NEAR","NEARUSD","NEARUSD"},
  {"AAVE","AAVEUSD","AAVEUSD"}, {"ETC","ETCUSD","XETCZUSD"},
  {"XLM","XLMUSD","XXLMZUSD"}, {"TRX","TRXUSD","TRXUSD"},
  {"HBAR","HBARUSD","HBARUSD"}, {"SUI","SUIUSD","SUIUSD"},
  {"TON","TONUSD","TONUSD"}, {"SHIB","SHIBUSD","SHIBUSD"},
  {"PEPE","PEPEUSD","PEPEUSD"}, {"ICP","ICPUSD","ICPUSD"}
};
inline CoinEntry coinAt(uint8_t i) {
  CoinEntry entry{};
  if(i>=kCoinCount)return entry;
#ifdef ARDUINO
  memcpy_P(&entry,&kCoinCatalog[i],sizeof(entry));
#else
  entry=kCoinCatalog[i];
#endif
  return entry;
}
inline bool validCoinMask(uint32_t mask) {
  if(!mask||(mask&~kCoinMask))return false;
  uint8_t count=0;
  for(;mask;mask&=mask-1)if(++count>kCoinSlots)return false;
  return true;
}
inline int coinSlot(uint32_t mask,uint8_t index) {
  if(index>=kCoinCount||!(mask&(1UL<<index)))return -1;
  uint8_t slot=0;
  for(uint8_t i=0;i<index;++i)if(mask&(1UL<<i))++slot;
  return slot<kCoinSlots?slot:-1;
}
// Match a response key among the selected coins. Compare just the key in
// flash and keep the slot while scanning; no full CoinEntry copy or second
// catalog scan. The caller has already checked validCoinMask().
inline uint32_t selectedCoinKey(uint32_t mask,const char* key,uint8_t& slot) {
  slot=0;
  for(uint8_t i=0; mask&&i<kCoinCount; ++i,mask>>=1){
    if(!(mask&1))continue;
#ifdef ARDUINO
    if(!strcmp_P(key,&kCoinCatalog[i].key[0]))return uint32_t(1)<<i;
#else
    if(!strcmp(key,kCoinCatalog[i].key))return uint32_t(1)<<i;
#endif
    ++slot;
  }
  return 0;
}
constexpr size_t kTickerUrlCapacity=80;
inline bool tickerUrl(uint32_t mask,char (&url)[kTickerUrlCapacity]) {
  if(!validCoinMask(mask))return false;
  const char prefix[]="https://api.kraken.com/0/public/Ticker?pair=";
  static_assert(sizeof(prefix)+kCoinSlots*9<=kTickerUrlCapacity,"URL budget");
  strcpy(url,prefix);
  bool first=true;
  for(uint8_t i=0;i<kCoinCount;++i)if(mask&(1UL<<i)){
    if(!first)strcat(url,",");
    strcat(url,coinAt(i).pair);first=false;
  }
  return true;
}
}
