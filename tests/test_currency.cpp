// Tries the exchange rate reader (src/MiniCurrency.h) on a computer. Build
// and run from the repository folder (ArduinoJson 7 source folder needed):
//   g++ -std=c++17 -Wall -Wextra -I src -I <ArduinoJson>/src tests/test_currency.cpp -o /tmp/test_currency
//   /tmp/test_currency
//
// The answers below are shortened copies of real answers of the three
// sources (12.12.2026). Checks that each source gives the right rates,
// that monobank's PLN is a cross rate, that broken or doubled items throw
// the whole answer away, the text and age helpers, and which chosen
// currencies each source can show.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include "MiniBlockReader.h"
#include "MiniCurrency.h"
#include "MiniRegionalFraming.h"

using namespace uspmini;

// Prints one check and gives 1 when it failed.
static int check(const char* name, bool ok) {
  std::printf("%-50s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

// Feeds a whole answer; true and the rates when it was valid.
static bool scan(CurrencySource source, const char* body, CurrencyRates& out) {
  CurrencyScan s(source);
  for (const char* p = body; *p; p++)
    if (!s.feed(*p)) return false;
  return s.finish(out);
}

static const char kPrivat[] =
    R"([{"ccy":"EUR","base_ccy":"UAH","buy":"48.68000","sale":"49.50495"},)"
    R"({"ccy":"USD","base_ccy":"UAH","buy":"45.05000","sale":"45.45455"}])";
static const char kMono[] =
    R"([{"currencyCodeA":840,"currencyCodeB":980,"date":1797026773,"rateBuy":45.06,"rateSell":45.4442},)"
    R"({"currencyCodeA":978,"currencyCodeB":980,"date":1797026773,"rateBuy":48.7,"rateSell":49.4511},)"
    R"({"currencyCodeA":978,"currencyCodeB":840,"date":1797026773,"rateBuy":1.076,"rateSell":1.086},)"
    R"({"currencyCodeA":826,"currencyCodeB":980,"date":1797092101,"rateCross":60.6136},)"
    R"({"currencyCodeA":985,"currencyCodeB":980,"date":1797092101,"rateCross":11.0196}])";
static const char kNbu[] =
    "[\n{ \n\"r030\":840,\"txt\":\"Долар США\",\"rate\":45.2412,\"cc\":\"USD\","
    "\"exchangedate\":\"14.12.2026\",\"special\":\"N\"\n }\n,"
    "{ \n\"r030\":978,\"txt\":\"Євро\",\"rate\":48.9931,\"cc\":\"EUR\","
    "\"exchangedate\":\"14.12.2026\",\"special\":null\n }\n,"
    "{ \n\"r030\":985,\"txt\":\"Злотий\",\"rate\":10.9524,\"cc\":\"PLN\","
    "\"exchangedate\":\"14.12.2026\",\"special\":null\n }\n]\n";

// Each source gives its rates as expected.
static int goodAnswers() {
  int failed = 0;
  CurrencyRates r;
  failed += check("PrivatBank answer read", scan(CurrencySource::Privat, kPrivat, r));
  failed += check("PrivatBank USD 45.05 / 45.4546",
                  r.rows[0].kind == RateKind::BuySell && r.rows[0].buy == 450500 &&
                      r.rows[0].sell == 454546);
  failed += check("PrivatBank has no PLN", r.rows[2].kind == RateKind::None);
  CurrencyRates m;
  failed += check("monobank answer read", scan(CurrencySource::Mono, kMono, m));
  failed += check("monobank EUR is EUR/UAH, not EUR/USD",
                  m.rows[1].kind == RateKind::BuySell && m.rows[1].buy == 487000 &&
                      m.rows[1].sell == 494511);
  failed += check("monobank PLN is a cross rate",
                  m.rows[2].kind == RateKind::Cross && m.rows[2].buy == 110196);
  CurrencyRates n;
  failed += check("NBU answer read (new lines, Cyrillic)", scan(CurrencySource::Nbu, kNbu, n));
  failed += check("NBU official rates and date",
                  n.rows[0].kind == RateKind::Official && n.rows[0].buy == 452412 &&
                      n.rows[2].buy == 109524 && !strcmp(n.date, "14.12.2026"));
  return failed;
}

// Broken answers are thrown away as a whole.
static int badAnswers() {
  CurrencyRates r;
  int failed = 0;
  failed += check("cut answer refused",
                  !scan(CurrencySource::Privat, R"([{"ccy":"USD","base_ccy":"UAH","buy":"45.05")", r));
  failed += check("broken rate refused",
                  !scan(CurrencySource::Privat,
                        R"([{"ccy":"USD","base_ccy":"UAH","buy":"45,05","sale":"45.4"}])", r));
  failed += check("currency twice refused",
                  !scan(CurrencySource::Privat,
                        R"([{"ccy":"USD","base_ccy":"UAH","buy":"45","sale":"46"},)"
                        R"({"ccy":"USD","base_ccy":"UAH","buy":"45","sale":"46"}])", r));
  failed += check("NBU rates of two days refused",
                  !scan(CurrencySource::Nbu,
                        R"([{"cc":"USD","rate":45.1,"exchangedate":"13.12.2026"},)"
                        R"({"cc":"EUR","rate":48.9,"exchangedate":"14.12.2026"}])", r));
  failed += check("text after the list refused",
                  !scan(CurrencySource::Privat, R"([{"ccy":"USD","base_ccy":"UAH","buy":"45","sale":"46"}]x)", r));
  failed += check("comma before ] refused",
                  !scan(CurrencySource::Privat, R"([{"ccy":"USD","base_ccy":"UAH","buy":"45","sale":"46"},])", r));
  failed += check("answer without wanted currencies refused",
                  !scan(CurrencySource::Mono, R"([{"currencyCodeA":826,"currencyCodeB":980,"rateCross":60.1}])", r));
  failed += check("not a list refused", !scan(CurrencySource::Privat, R"({"error":"busy"})", r));
  failed += check("zero rate refused",
                  !scan(CurrencySource::Mono, R"([{"currencyCodeA":840,"currencyCodeB":980,"rateBuy":0,"rateSell":45}])", r));
  return failed;
}

// Text, age and wait helpers.
static int helpers() {
  int32_t v = 0;
  char text[12];
  int failed = 0;
  failed += check("rate text rounds the fifth decimal", rateFromText("49.50495", v) && v == 495050);
  failed += check("rate text without decimals", rateFromText("45", v) && v == 450000);
  failed += check("rate text refuses signs and letters",
                  !rateFromText("-45", v) && !rateFromText("4e1", v) && !rateFromText("", v));
  formatRate(454546, 2, text);
  failed += check("45.4546 shown as 45.45", !strcmp(text, "45.45"));
  formatRate(110196, 4, text);
  failed += check("11.0196 shown with 4 decimals", !strcmp(text, "11.0196"));
  formatRate(494999, 2, text);
  failed += check("49.4999 shown as 49.50", !strcmp(text, "49.50"));
  failed += check("rates fresh, then old; never taken off for their age",
                  ratesAge(0) == RatesAge::Fresh && ratesAge(kRatesFreshMs) == RatesAge::Stale &&
                      ratesAge(24UL * 3600 * 1000) == RatesAge::Stale &&
                      ratesAge(UINT32_MAX) == RatesAge::Stale);
  failed += check("wait: hour after success, 10 min after failure",
                  currencyDelay(true, 200) == 3600000UL && currencyDelay(false, 500) == 600000UL &&
                      currencyDelay(false, 429) == 3600000UL);
  return failed;
}

// Which chosen currencies each source can show (review CUR-01).
static int shownRows() {
  int failed = 0;
  failed += check("PrivatBank gives USD and EUR, no PLN",
                  currencySupported(CurrencySource::Privat, false) == 3 &&
                      currencySupported(CurrencySource::Privat, true) == 3);
  failed += check("NBU gives all three on every chip",
                  currencySupported(CurrencySource::Nbu, false) == kCurrencyAll &&
                      currencySupported(CurrencySource::Nbu, true) == kCurrencyAll);
  failed += check("monobank: all on ESP32, none on ESP8266",
                  currencySupported(CurrencySource::Mono, false) == kCurrencyAll &&
                      currencySupported(CurrencySource::Mono, true) == 0);
  failed += check("PrivatBank with USD+EUR+PLN shows USD+EUR",
                  currencyShown(CurrencySource::Privat, 7, false) == 3);
  failed += check("PrivatBank with only PLN shows nothing",
                  currencyShown(CurrencySource::Privat, 4, false) == 0);
  failed += check("PrivatBank with EUR+PLN shows EUR only",
                  currencyShown(CurrencySource::Privat, 6, true) == 2);
  failed += check("NBU with only PLN shows PLN",
                  currencyShown(CurrencySource::Nbu, 4, true) == 4);
  failed += check("monobank on ESP8266 shows nothing",
                  currencyShown(CurrencySource::Mono, 7, true) == 0);
  failed += check("a chosen currency is never added",
                  currencyShown(CurrencySource::Nbu, 1, false) == 1 &&
                      currencyShown(CurrencySource::Mono, 2, false) == 2);
  return failed;
}

// Which currency choices the panel takes from the web page (review CUR-01).
static int saving() {
  int failed = 0;
  const auto privat = CurrencySource::Privat;
  failed += check("save: only PLN with PrivatBank refused",
                  !currencySaveAllowed(false, true, privat, 4, false));
  failed += check("restore: old backup with only PLN and PrivatBank taken",
                  currencySaveAllowed(true, true, privat, 4, false));
  failed += check("save: only PLN with PrivatBank, screen off, taken",
                  currencySaveAllowed(false, false, privat, 4, true));
  failed += check("save: USD+EUR+PLN with PrivatBank kept as chosen",
                  currencySaveAllowed(false, true, privat, 7, false) &&
                      currencyShown(privat, 7, false) == 3);
  failed += check("save: only PLN with NBU taken",
                  currencySaveAllowed(false, true, CurrencySource::Nbu, 4, true));
  failed += check("save: monobank on ESP8266 refused, restore taken",
                  !currencySaveAllowed(false, true, CurrencySource::Mono, 7, true) &&
                      currencySaveAllowed(true, true, CurrencySource::Mono, 7, true));
  return failed;
}

// A connection that counts how often it is asked, and gives at most 512
// bytes at once.
struct Connection {
  std::string data;
  size_t at = 0;
  unsigned calls = 0;   // available() and read() together
  bool expired() const { return false; }
  bool connected() const { return at < data.size(); }
  int available() { ++calls; return int(std::min<size_t>(512, data.size() - at)); }
  int read(uint8_t* to, size_t size) {
    ++calls;
    std::memcpy(to, data.data() + at, size);
    at += size;
    return int(size);
  }
};

// The whole list of monobank (8.5 KB) as CurrencySink in MiniClient.cpp
// reads it. Asked for every byte, the TLS connection of the ESP8266 needed
// up to 2 seconds, the whole time limit, and the rates were then missing.
static int fullAnswer() {
  std::string body(kMono, sizeof(kMono) - 2);   // without the "]"
  while (body.size() < 8400)
    body += R"(,{"currencyCodeA":826,"currencyCodeB":980,"date":1797092101,"rateCross":60.6136})";
  body += "]";
  Connection connection{body};
  BlockReader<Connection> blocks(connection, []() {});
  FramedReader<BlockReader<Connection>> framed(blocks, int(body.size()), false, kCurrencyBodyMax);
  CurrencyScan rates(CurrencySource::Mono);
  bool good = true;
  for (int c = framed.next(); c >= 0; c = framed.next()) good = good && rates.feed(char(c));
  CurrencyRates r;
  int failed = check("8.5 KB of monobank read in blocks",
                     good && framed.complete() && rates.finish(r) && r.rows[0].buy == 450600);
  failed += check("the connection is asked in blocks, not for each byte",
                  connection.calls < body.size() / 50);
  return failed;
}

int main() {
  const int failed = goodAnswers() + badAnswers() + helpers() + shownRows() + saving() +
                     fullAnswer();
  std::printf("%s\n", failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
