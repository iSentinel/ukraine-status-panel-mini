// Host coverage for the opt-in profile. test_currency.cpp covers normal builds.
#define USP_MINI_MONO_IRAM 1
#include "MiniCurrency.h"
#include <cassert>
#include <cstdio>
#include <string>

using namespace uspmini;

static void testAdmission() {
  using namespace monoiram;
  static_assert(enabled, "test needs the opt-in profile");
  static_assert(initialRx == 9216 && maxRx == 10240, "unexpected RX profile");
  for (uint16_t rx : {initialRx, maxRx}) {
    assert(!fits(rx, 0));
    assert(!fits(rx, requiredBlock(rx) - 1));
    assert(fits(rx, requiredBlock(rx)));
    assert(next(rx, false) == rx);
    assert(next(rx, true) == maxRx);
  }
  assert(usedDuringConnect(16000, 5600) == 10400);
  assert(usedDuringConnect(8000, 9000) == 0);
  // RX in IRAM: the drop covers it. RX fell back to DRAM: only TX moved.
  assert(placedInIram(9216, 9216 + 512));
  assert(!placedInIram(9216, 512));
  assert(!placedInIram(10240, 10239));
  assert(!fits(4096, 32768));
  assert(!fits(16384, 32768));
}

static void testSelection() {
  for (bool esp8266 : {false, true}) {
    assert(currencyShown(CurrencySource::Mono, 7, esp8266) == 7);
    assert(currencyShown(CurrencySource::Mono, 4, esp8266) == 4);
    assert(currencySaveAllowed(false, true, CurrencySource::Mono, 4, esp8266));
    assert(!currencySaveAllowed(false, true, CurrencySource::Privat, 4, esp8266));
    assert(currencyShown(CurrencySource::Nbu, 7, esp8266) == 7);
  }
}

static void testLargeList() {
  std::string body = R"([{"currencyCodeA":840,"currencyCodeB":980,"rateBuy":40,"rateSell":41},)";
  while (body.size() < 8300)
    body += R"({"currencyCodeA":978,"currencyCodeB":840,"rateCross":1.1},)";
  body += R"({"currencyCodeA":978,"currencyCodeB":980,"rateBuy":45,"rateSell":46},)";
  body += R"({"currencyCodeA":985,"currencyCodeB":980,"rateCross":11.25}])";
  assert(body.size() > 8192 && body.size() < kCurrencyBodyMax);
  CurrencyScan scan(CurrencySource::Mono);
  CurrencyRates rates;
  for (char c : body) assert(scan.feed(c));
  assert(scan.finish(rates));
  assert(rates.rows[0].kind == RateKind::BuySell && rates.rows[0].buy == 400000);
  assert(rates.rows[1].kind == RateKind::BuySell && rates.rows[1].sell == 460000);
  assert(rates.rows[2].kind == RateKind::Cross && rates.rows[2].buy == 112500);
  assert(rates.rows[2].sell == 0);
}

int main() {
  testAdmission();
  testSelection();
  testLargeList();
  puts("test_mono_iram: OK");
}
