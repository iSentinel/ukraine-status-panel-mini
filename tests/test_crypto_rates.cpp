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
  assert(rates.cents[0]==12123456 && rates.cents[1]==321035 && rates.cents[2]==6891);
  doc["result"]["XXBTZUSD"]["c"][0] = "1.00";
  doc["result"]["SOLUSD"]["c"][0] = -3;
  assert(!parseTicker(doc.as<JsonVariantConst>(), rates));
  assert(rates.cents[0]==12123456 && rates.cents[2]==6891);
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
    assert(validCoinList(v["crypto"])==(n>=1 && n<=7));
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

int main() {
  priceTests();
  tickerTests();
  settingsTests();
  assert(tickerAge(899999)==RatesAge::Fresh);
  assert(tickerAge(900000)==RatesAge::Stale);
  assert(tickerAge(3600000)==RatesAge::Expired);
  puts("PASS: USD precision, atomic prices, migration, selection, rotation and expiry");
}
