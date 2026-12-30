// Tries the exchange rate reader (src/MiniCurrency.h) on a computer. Build
// and run from the repository folder (ArduinoJson 7 source folder needed):
//   g++ -std=c++17 -Wall -Wextra -I src -I <ArduinoJson>/src tests/test_currency.cpp -o /tmp/test_currency
//   /tmp/test_currency
//
// The answers below are shortened copies of real answers of the three
// sources (12.12.2026). Checks that each source gives the right rates,
// that monobank's PLN is a cross rate, that broken or doubled items throw
// the whole answer away, the text and age helpers, and which chosen
// currencies each source can show. Also the project's own file with the
// monobank rates for the ESP8266 (tools/mono_rates.py): its time of
// collection and how old its rates are.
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
// The project's rates file, exactly as tools/mono_rates.py writes it
// (tests/test_mono_rates.py checks the same text).
static const char kMonoFile[] =
    R"([{"src":"monobank","t":1797480000,"v":1},)"
    R"({"currencyCodeA":840,"currencyCodeB":980,"date":1797470000,"rateBuy":45.06,"rateSell":45.4442},)"
    R"({"currencyCodeA":978,"currencyCodeB":980,"date":1797470000,"rateBuy":48.2,"rateSell":48.8},)"
    R"({"currencyCodeA":985,"currencyCodeB":980,"date":1797470000,"rateCross":11.25}])" "\n";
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
                  currencySupported(CurrencySource::Privat) == 3);
  failed += check("NBU gives all three",
                  currencySupported(CurrencySource::Nbu) == kCurrencyAll);
  failed += check("monobank gives all three",
                  currencySupported(CurrencySource::Mono) == kCurrencyAll);
  failed += check("monobank: file on ESP8266, the bank on ESP32",
                  monoFromFile(true) && !monoFromFile(false));
  failed += check("PrivatBank with USD+EUR+PLN shows USD+EUR",
                  currencyShown(CurrencySource::Privat, 7) == 3);
  failed += check("PrivatBank with only PLN shows nothing",
                  currencyShown(CurrencySource::Privat, 4) == 0);
  failed += check("PrivatBank with EUR+PLN shows EUR only",
                  currencyShown(CurrencySource::Privat, 6) == 2);
  failed += check("NBU with only PLN shows PLN",
                  currencyShown(CurrencySource::Nbu, 4) == 4);
  failed += check("monobank with only PLN shows PLN",
                  currencyShown(CurrencySource::Mono, 4) == 4);
  failed += check("a chosen currency is never added",
                  currencyShown(CurrencySource::Nbu, 1) == 1 &&
                      currencyShown(CurrencySource::Mono, 2) == 2);
  return failed;
}

// Which currency choices the panel takes from the web page (review CUR-01).
static int saving() {
  int failed = 0;
  const auto privat = CurrencySource::Privat;
  failed += check("save: only PLN with PrivatBank refused",
                  !currencySaveAllowed(false, true, privat, 4));
  failed += check("restore: old backup with only PLN and PrivatBank taken",
                  currencySaveAllowed(true, true, privat, 4));
  failed += check("save: only PLN with PrivatBank, screen off, taken",
                  currencySaveAllowed(false, false, privat, 4));
  failed += check("save: USD+EUR+PLN with PrivatBank kept as chosen",
                  currencySaveAllowed(false, true, privat, 7) &&
                      currencyShown(privat, 7) == 3);
  failed += check("save: only PLN with NBU taken",
                  currencySaveAllowed(false, true, CurrencySource::Nbu, 4));
  failed += check("save: monobank taken",
                  currencySaveAllowed(false, true, CurrencySource::Mono, 7));
  return failed;
}

// The time of collection that an answer names (0: none), or -1 when the
// answer is not valid.
static int64_t fileTimeOf(CurrencySource source, const char* body) {
  CurrencyScan s(source);
  for (const char* p = body; *p; p++)
    if (!s.feed(*p)) return -1;
  CurrencyRates r;
  return s.finish(r) ? int64_t(s.fileTime()) : -1;
}

// The project's file with the monobank rates (ESP8266).
static int ratesFile() {
  int failed = 0;
  CurrencyRates r;
  failed += check("rates file read", scan(CurrencySource::Mono, kMonoFile, r));
  failed += check("rates file USD 45.06 / 45.4442",
                  r.rows[0].kind == RateKind::BuySell && r.rows[0].buy == 450600 &&
                      r.rows[0].sell == 454442);
  failed += check("rates file EUR 48.2 / 48.8",
                  r.rows[1].kind == RateKind::BuySell && r.rows[1].buy == 482000 &&
                      r.rows[1].sell == 488000);
  failed += check("rates file PLN is a cross rate",
                  r.rows[2].kind == RateKind::Cross && r.rows[2].buy == 112500);
  failed += check("rates file fits one small answer", sizeof(kMonoFile) - 1 <= 512);
  failed += check("rates file names its time of collection",
                  fileTimeOf(CurrencySource::Mono, kMonoFile) == 1797480000);
  failed += check("the bank's own answer names no such time",
                  fileTimeOf(CurrencySource::Mono, kMono) == 0);
  failed += check("the time item counts only for monobank",
                  fileTimeOf(CurrencySource::Nbu,
                             R"([{"t":1797480000},{"r030":840,"rate":45.2,"cc":"USD",)"
                             R"("exchangedate":"14.12.2026"}])") == 0);
  failed += check("a time that is not a whole number is not taken",
                  fileTimeOf(CurrencySource::Mono,
                             R"([{"t":"1797480000"},{"currencyCodeA":985,"currencyCodeB":980,)"
                             R"("rateCross":11.25}])") == 0);
  failed += check("only the time and no pair: no rates",
                  !scan(CurrencySource::Mono, R"([{"src":"monobank","t":1797480000,"v":1}])", r));
  return failed;
}

// How old the rates of the file are: counted from the file, not from the download.
static int ratesFileAges() {
  int failed = 0;
  const uint32_t made = 1797480000;
  uint32_t age = 99;
  failed += check("file without a time is refused", !ratesFileAge(made, 0, age));
  failed += check("file of this moment is new", ratesFileAge(made, made, age) && age == 0);
  failed += check("file of an hour ago is an hour old",
                  ratesFileAge(int64_t(made) + 3600, made, age) && age == 3600);
  failed += check("file of an hour ago is still fresh on the screen",
                  ratesAge(age * 1000UL, true) == RatesAge::Fresh);
  // GitHub starts the collection only a few times a day.
  failed += check("file of twelve hours ago is still fresh on the screen",
                  ratesFileAge(int64_t(made) + 12 * 3600, made, age) &&
                      ratesAge(age * 1000UL, true) == RatesAge::Fresh);
  failed += check("the bank's own answer of twelve hours ago is old",
                  ratesAge(age * 1000UL) == RatesAge::Stale);
  failed += check("file of a day ago is shown as old",
                  ratesFileAge(int64_t(made) + 24 * 3600, made, age) &&
                      ratesAge(age * 1000UL, true) == RatesAge::Stale);
  failed += check("clock a little behind the file: new",
                  ratesFileAge(int64_t(made) - kRatesFileAheadSec, made, age) && age == 0);
  failed += check("file from the future is refused",
                  !ratesFileAge(int64_t(made) - kRatesFileAheadSec - 1, made, age));
  failed += check("very old file keeps the largest age",
                  ratesFileAge(int64_t(made) + 400LL * 86400, made, age) &&
                      age == kRatesFileAgeCapSec &&
                      ratesAge(age * 1000UL, true) == RatesAge::Stale);
  failed += check("largest age fits the millisecond counter",
                  uint64_t(kRatesFileAgeCapSec) * 1000 < 0x80000000ULL * 2 - 1);
  failed += check("clock not set yet: file is refused", !ratesFileAge(0, made, age));
  // Measured in December 2026: the longest pause between two starts of one
  // scheduled job of this project was 15.6 hours (16 here), of all of them
  // together 12 hours. Then the panel holds the file until its next request.
  failed += check("a working collection never shows as old",
                  16UL * 3600 * 1000 + kMonoFilePollMs < kRatesFileFreshMs);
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
                     ratesFile() + ratesFileAges() + fullAnswer();
  std::printf("%s\n", failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
