// Host tests for Kraken prices, old settings and the two independent screens.
#include "MiniCryptoRates.h"
#include "MiniRotation.h"
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace uspmini;

static void priceTests() {
  uint32_t cents = 0;
  for (const char* bad : {"", "0", "0.004", "-1", ".3", "1.", "1e3", "12x", "9999999.995", "10000000"})
    assert(!parseUsd(bad, cents));
  assert(parseUsd("132456.784999", cents) && cents == 13245678);
  assert(parseUsd("132456.785000", cents) && cents == 13245679);
  assert(parseUsd("9999999.99", cents) && cents == 999999999);
  char value[12];
  formatUsd(cents, value);
  assert(!strcmp(value, "9999999.99"));
  assert(parseUsd("0.005", cents) && cents == 1);
  formatUsd(cents, value);
  assert(!strcmp(value, "0.01"));
}

static void tickerTests() {
  JsonDocument doc;
  assert(!deserializeJson(doc, R"({"error":[],"result":{
    "SOLUSD":{"c":["68.91","0.1"]},"XXBTZUSD":{"c":["121234.56","0"]},
    "XETHZUSD":{"c":["3210.35","0"]}}})"));
  CryptoRates rates;
  assert(parseTicker(doc.as<JsonVariantConst>(), rates));
  assert(rates.units[0]==12123456 && rates.units[1]==321035 && rates.units[2]==6891);
  doc["result"]["XXBTZUSD"]["c"][0] = "1.00";
  doc["result"]["SOLUSD"]["c"][0] = -3;
  assert(!parseTicker(doc.as<JsonVariantConst>(), rates));
  assert(rates.units[0]==12123456 && rates.units[2]==6891);
  doc["result"]["SOLUSD"]["c"][0] = "12";
  doc["error"].add("rate limited");
  assert(!parseTicker(doc.as<JsonVariantConst>(), rates));
  doc.remove("error");
  assert(!parseTicker(doc.as<JsonVariantConst>(), rates));
  doc["error"].to<JsonArray>();
  doc["result"].remove("XETHZUSD");
  assert(!parseTicker(doc.as<JsonVariantConst>(), rates));
}

static void settingsTests() {
  JsonDocument doc;
  assert(!deserializeJson(doc, R"({"source":0,"list":3})"));
  const auto v=doc.as<JsonVariantConst>();
  assert(validCoinList(v["crypto"]));
  assert((v["crypto"] | kAllCoins)==7);
  for (int n=-1;n<=8;++n) {
    doc["crypto"]=n;
    assert(validCoinList(v["crypto"])==(n>=1 && n<=8));
  }
  doc["crypto"]=nullptr;
  assert(!validCoinList(v["crypto"]));
  doc["crypto"]="1";
  assert(!validCoinList(v["crypto"]));
  assert(!(kDefaultScreens & kCryptoPageMask));
  assert(visibleScreens(kCryptoPageMask)==64);
  assert(!strcmp(pageName(Page::Crypto),"crypto"));
  Rotation r;
  const auto mask=kCurrencyPageMask|kCryptoPageMask;
  assert(r.update(0,mask,5,false)==Page::Currency);
  assert(r.update(5000,mask,5,false)==Page::Crypto);
  assert(r.update(5010,mask,5,true)==Page::Alert);
  assert(r.update(5020,mask,5,false)==Page::Currency);
}

static void catalogTests() {
  static_assert(sizeof(CryptoRates)<=24,"three-slot price memory budget");
  for(uint8_t i=0;i<kCoinCount;++i){
    const auto entry=coinAt(i);
    assert(entry.code[0]&&entry.pair[0]&&entry.key[0]);
    for(uint8_t j=0;j<i;++j){
      assert(strcmp(entry.code,coinAt(j).code));
      assert(strcmp(entry.key,coinAt(j).key));
    }
    assert(validCoinMask(1UL<<i)&&coinSlot(1UL<<i,i)==0);
  }
  assert(!validCoinMask(0)&&!validCoinMask(15)&&!validCoinMask(1UL<<24));
  const uint32_t mask=(1UL<<2)|(1UL<<21)|(1UL<<22);
  char url[kTickerUrlCapacity];
  assert(tickerUrl(mask,url));
  assert(!strcmp(url,"https://api.kraken.com/0/public/Ticker?pair=SOLUSD,SHIBUSD,PEPEUSD"));
  assert(!tickerUrl(15,url));
  assert(coinSlot(mask,2)==0&&coinSlot(mask,21)==1&&coinSlot(mask,22)==2);
  JsonDocument doc;
  assert(!deserializeJson(doc,R"({"error":[],"result":{
    "SHIBUSD":{"c":["0.0000032520"]},"PEPEUSD":{"c":["0.000003620"]},
    "SOLUSD":{"c":["57.34"]}}})"));
  CryptoRates rates;rates.mask=mask;
  assert(parseTicker(doc.as<JsonVariantConst>(),rates));
  char out[12];
  formatCoinUsd(rates,0,out);assert(!strcmp(out,"57.34"));
  formatCoinUsd(rates,1,out);assert(!strcmp(out,"0.00000325"));
  formatCoinUsd(rates,2,out);assert(!strcmp(out,"0.00000362"));
  doc["result"].remove("PEPEUSD");
  assert(!parseTicker(doc.as<JsonVariantConst>(),rates));
  assert(rates.mask==mask&&rates.units[2]==362);
  doc["crypto"]=mask;assert(validCoinList(doc["crypto"]));
  doc["crypto"]=15;assert(!validCoinList(doc["crypto"]));
  uint32_t units=0;uint8_t decimals=0;
  assert(parseCoinUsd("0.123605",units,decimals)&&units==12360500&&decimals==8);
  assert(!parseCoinUsd("0.000000004",units,decimals));
  assert(!parseCoinUsd("0.123x",units,decimals));
  assert(parseCoinUsd("0.999999999",units,decimals)&&units==100000000);
}

int main() {
  catalogTests();
  priceTests();
  tickerTests();
  settingsTests();
  assert(tickerAge(899999)==RatesAge::Fresh);
  assert(tickerAge(900000)==RatesAge::Stale);
  // Old prices stay on the screen: they are never taken off for their age.
  assert(tickerAge(3600000)==RatesAge::Stale);
  assert(tickerAge(UINT32_MAX)==RatesAge::Stale);
  puts("PASS: USD precision, atomic prices, migration, selection, rotation and age");
}
