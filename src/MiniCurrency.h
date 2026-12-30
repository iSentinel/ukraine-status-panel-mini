#pragma once
// Exchange rates for the currency screen (review USP-066..069).
//
// Three sources, one chosen in the web page:
//   PrivatBank card rates  https://api.privatbank.ua/p24api/pubinfo?json&exchange&coursid=11
//     [{"ccy":"USD","base_ccy":"UAH","buy":"45.05000","sale":"45.45455"}, ...]
//     Numbers come as text. There is no PLN in this list.
//   monobank               https://api.monobank.ua/bank/currency
//     [{"currencyCodeA":840,"currencyCodeB":980,"date":...,"rateBuy":45.06,
//       "rateSell":45.4442}, ...]  (107 items, about 8.5 KB)
//     PLN (985) has only "rateCross": shown as a cross rate, never as buy/sell.
//     The ESP8266 has no memory for that answer, which comes in one piece.
//     It reads this project's own small file with the same three items
//     and the time of collection (docs/MONOBANK_RATES_FILE.md):
//     [{"src":"monobank","t":1797480000,"v":1},{"currencyCodeA":840, ...}, ...]
//   National Bank (NBU)    https://bank.gov.ua/NBUStatService/v1/statdirectory/exchange?json
//     [{"r030":840,"txt":"...","rate":45.2412,"cc":"USD",
//       "exchangedate":"14.12.2026"}, ...]  (45 items, about 5.5 KB)
//     The official rate, not a rate anyone buys or sells at.
// All rates are hryvnias for one unit of the other currency.
//
// The answers are read byte by byte (CurrencyScan): each item of the list
// is parsed on its own in a small buffer, so the whole answer is never
// held in memory. Only plain C++ and ArduinoJson here, so the host tests
// can check it (tests/test_currency.cpp).
//
// A build with -D USP_MINI_CURRENCY=0 has no currency screen and asks no
// bank. This file stays in it: the settings of the screen are still kept,
// so an update can move between builds without losing them, and the other
// screens with prices use RatesAge and currencyDelay() from here.
#ifndef USP_MINI_CURRENCY
#define USP_MINI_CURRENCY 1
#endif
#include <ArduinoJson.h>
#include "MiniMonoIram.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "MiniFlashText.h"   // USP_SNPRINTF(): format texts stay in flash

namespace uspmini {

// Where the rates come from: the "miniCurrency.source" setting.
enum class CurrencySource : uint8_t { Privat = 0, Mono = 1, Nbu = 2 };
constexpr bool validCurrencySource(int value) { return value >= 0 && value <= 2; }

// The currencies the screen can show, in screen order. Their bits in the
// "miniCurrency.list" setting: 1 USD, 2 EUR, 4 PLN.
constexpr int kCurrencyCount = 3;
constexpr uint8_t kCurrencyAll = 7;
constexpr uint8_t kCurrencyDefault = 3;   // USD and EUR
constexpr bool validCurrencyList(int value) { return value > 0 && value <= kCurrencyAll; }
// ISO 4217 letters and numbers of the currencies, in screen order.
// "inline": one copy of the list for the whole firmware.
inline constexpr const char* kCurrencyCodes[kCurrencyCount] = {"USD", "EUR", "PLN"};
constexpr int kCurrencyNumbers[kCurrencyCount] = {840, 978, 985};
constexpr int kHryvniaNumber = 980;

// What one row of the screen shows.
enum class RateKind : uint8_t {
  None,      // no rate from this source: "-"
  BuySell,   // a bank's buy and sell rates
  Official,  // the National Bank's rate (for reference only)
  Cross,     // monobank's cross rate (neither buy nor sell)
};
// One currency. Rates are in 1/10000 of a hryvnia (45.4545 = 454545).
// Official and cross rates use `buy` only.
struct CurrencyRow {
  RateKind kind = RateKind::None;
  int32_t buy = 0, sell = 0;
};
// Rates of all currencies from one answer of the source.
struct CurrencyRates {
  CurrencyRow rows[kCurrencyCount];
  char date[11] = "";   // NBU only: the day the rate is for, "14.12.2026"
};

// Largest believable rate: 10000 hryvnias for one unit.
constexpr int32_t kRateMax = 100000000;
// Bytes of one list item kept for parsing. A longer item is skipped (its
// currency then shows "-"); the wanted items are about 100 bytes.
constexpr uint16_t kCurrencyItemMax = 200;
// Largest answer read (monobank sends about 8.5 KB).
constexpr uint32_t kCurrencyBodyMax = 16384;

// Index of a currency by its letters ("USD") or -1.
inline int currencyByCode(const char* code) {
  for (int i = 0; i < kCurrencyCount; i++)
    if (code && !strcmp(code, kCurrencyCodes[i])) return i;
  return -1;
}
// Index of a currency by its ISO number (840) or -1.
inline int currencyByNumber(int number) {
  for (int i = 0; i < kCurrencyCount; i++)
    if (number == kCurrencyNumbers[i]) return i;
  return -1;
}

// True when this firmware runs on the ESP8266 (SmallTV Ultra and others).
#if defined(ARDUINO_ARCH_ESP8266)
constexpr bool kCurrencyOnEsp8266 = true;
#else
constexpr bool kCurrencyOnEsp8266 = false;
#endif

// True when the monobank rates come from this project's file and not from
// the bank itself: on an ESP8266 build without USP_MINI_MONO_IRAM, which
// lacks room for the bank's large TLS record.
constexpr bool monoFromFile(bool esp8266) { return esp8266 && !monoiram::enabled; }
// Where the file is. A fork that collects its own file names its address
// here or with -D USP_MONO_RATES_URL=... in the build flags.
#ifndef USP_MONO_RATES_URL
#define USP_MONO_RATES_URL "https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/rates-data/monobank.json"
#endif
// GitHub keeps a copy of the file for about five minutes; a copy it has
// kept longer than this many seconds is refused.
constexpr uint32_t kMonoFileMaxAgeSec = 600;
// The file is asked every half hour, the bank itself every hour. GitHub
// starts the jobs that make the file only a few times a day (see
// kRatesFileFreshMs), so the panel looks often to pick a new file up soon.
constexpr uint32_t kMonoFilePollMs = 30UL * 60 * 1000;
// The time of collection in the file may be this far ahead of the
// panel's clock, in seconds; a later time makes the file invalid.
constexpr uint32_t kRatesFileAheadSec = 300;
// Rates of a file older than this are shown with this age, in seconds:
// 30 days, so the age in milliseconds still fits the panel's counter.
constexpr uint32_t kRatesFileAgeCapSec = 30UL * 86400;
/**
 * How old the rates of the project's file are.
 *
 * @param now     the panel's clock, Unix seconds.
 * @param made    the time of collection written in the file (0: none).
 * @param ageSec  the age in seconds, at most kRatesFileAgeCapSec.
 * @return false when the file has no time or a time in the future: its
 *         rates are then not taken, because their age cannot be shown.
 */
inline bool ratesFileAge(int64_t now, uint32_t made, uint32_t& ageSec) {
  if (!made || int64_t(made) > now + kRatesFileAheadSec) return false;
  const int64_t age = now - int64_t(made);
  ageSec = age <= 0 ? 0 : age > kRatesFileAgeCapSec ? kRatesFileAgeCapSec : uint32_t(age);
  return true;
}

// The currencies a source can give, as bits of "miniCurrency.list"
// (review CUR-01):
//   PrivatBank card rates: USD and EUR only, its list has no PLN.
//   monobank: all three (on the ESP8266 from the project's file).
//   National Bank: all three.
constexpr uint8_t currencySupported(CurrencySource source) {
  return source == CurrencySource::Privat ? uint8_t(3) : kCurrencyAll;
}
// The rows the currency screen shows: chosen by the user and given by the
// source. 0 means none of the chosen currencies can come from this source
// (for example only PLN with PrivatBank): the screen then says so instead
// of showing empty rows. The stored choice itself is never changed.
constexpr uint8_t currencyShown(CurrencySource source, uint8_t list) {
  return uint8_t(list & currencySupported(source));
}
// Whether the panel takes a currency choice sent by the web page. A normal
// save may not leave the currency screen on (`screenOn`) with none of the
// chosen currencies given by the source. A restored backup is always taken
// (`restoring`), so an old one with only PLN and PrivatBank still loads;
// the screen then says that the source has none of them.
constexpr bool currencySaveAllowed(bool restoring, bool screenOn, CurrencySource source,
                                   uint8_t list) {
  return restoring || !screenOn || currencyShown(source, list) != 0;
}

// A rate written as text ("45.45455") in 1/10000 of a hryvnia, rounded.
// Returns false for anything that is not a plain positive decimal number.
inline bool rateFromText(const char* text, int32_t& out) {
  if (!text || !*text) return false;
  int64_t value = 0;
  int decimals = -1, digits = 0;   // decimals: digits after the point
  bool roundUp = false;
  for (const char* p = text; *p; p++) {
    if (*p == '.' && decimals < 0) { decimals = 0; continue; }
    if (*p < '0' || *p > '9') return false;
    if (++digits > 12) return false;
    if (decimals >= 4) {           // fifth decimal: rounding only
      if (decimals == 4) roundUp = *p >= '5';
      decimals++;
      continue;
    }
    value = value * 10 + (*p - '0');
    if (decimals >= 0) decimals++;
  }
  for (int d = decimals < 0 ? 0 : decimals; d < 4; d++) value *= 10;
  value += roundUp ? 1 : 0;
  if (value <= 0 || value > kRateMax) return false;
  out = int32_t(value);
  return true;
}
// A rate given as a JSON number (45.4442) in 1/10000 of a hryvnia.
inline bool rateFromNumber(JsonVariantConst v, int32_t& out) {
  if (!v.is<double>()) return false;
  const double value = v.as<double>() * 10000.0 + 0.5;
  if (!(value >= 1.0) || value > double(kRateMax)) return false;   // also refuses NaN
  out = int32_t(value);
  return true;
}

// How one list item was taken.
enum class ItemResult : uint8_t { Skipped, Taken, Invalid };

// One PrivatBank item. Pairs other than "currency to hryvnias" are skipped.
inline ItemResult privatItem(JsonObjectConst item, CurrencyRates& out, int& index) {
  index = currencyByCode(item[USP_KEY("ccy")].as<const char*>());
  const char* base = item[USP_KEY("base_ccy")].as<const char*>();
  if (index < 0 || !base || strcmp(base, "UAH")) return ItemResult::Skipped;
  CurrencyRow& row = out.rows[index];
  if (!rateFromText(item[USP_KEY("buy")].as<const char*>(), row.buy) ||
      !rateFromText(item[USP_KEY("sale")].as<const char*>(), row.sell)) return ItemResult::Invalid;
  row.kind = RateKind::BuySell;
  return ItemResult::Taken;
}
// One monobank item. Only "currency to hryvnias" pairs are taken: buy and
// sell when both are given, otherwise the cross rate.
inline ItemResult monoItem(JsonObjectConst item, CurrencyRates& out, int& index) {
  index = currencyByNumber(item[USP_KEY("currencyCodeA")] | 0);
  if (index < 0 || (item[USP_KEY("currencyCodeB")] | 0) != kHryvniaNumber) return ItemResult::Skipped;
  CurrencyRow& row = out.rows[index];
  if (!item[USP_KEY("rateBuy")].isNull() || !item[USP_KEY("rateSell")].isNull()) {
    if (!rateFromNumber(item[USP_KEY("rateBuy")], row.buy) ||
        !rateFromNumber(item[USP_KEY("rateSell")], row.sell)) return ItemResult::Invalid;
    row.kind = RateKind::BuySell;
    return ItemResult::Taken;
  }
  if (!rateFromNumber(item[USP_KEY("rateCross")], row.buy)) return ItemResult::Invalid;
  row.kind = RateKind::Cross;
  return ItemResult::Taken;
}
// One NBU item: the official rate and the day it is for ("dd.mm.yyyy").
inline ItemResult nbuItem(JsonObjectConst item, CurrencyRates& out, int& index) {
  index = currencyByCode(item[USP_KEY("cc")].as<const char*>());
  if (index < 0) return ItemResult::Skipped;
  const char* date = item[USP_KEY("exchangedate")].as<const char*>();
  if (!rateFromNumber(item[USP_KEY("rate")], out.rows[index].buy) || !date ||
      strlen(date) != 10) return ItemResult::Invalid;
  // All rates of one answer must be for the same day.
  if (out.date[0] && strcmp(out.date, date)) return ItemResult::Invalid;
  memcpy(out.date, date, sizeof(out.date));
  out.rows[index].kind = RateKind::Official;
  return ItemResult::Taken;
}

/**
 * Reads the answer of a source byte by byte. The answer must be one JSON
 * list of objects. Each object is copied into a small buffer and parsed on
 * its own. The rates count only when the whole list was read, no wanted
 * item was broken and no currency came twice.
 */
class CurrencyScan {
 public:
  explicit CurrencyScan(CurrencySource source) : source_(source) {}
  /** Take the next byte. Returns false when the answer cannot be valid. */
  bool feed(char c) {
    if (failed_) return false;
    const bool ok = depth_ == 0 ? outside(c) : inside(c);
    if (!ok) failed_ = true;
    return ok;
  }
  /** After the last byte: true and the rates when the answer was valid
   *  and had the rate of at least one of the currencies. */
  bool finish(CurrencyRates& out) const {
    if (failed_ || !closed_ || !seen_) return false;
    out = rates_;
    return true;
  }
  /** The time of collection that the project's rates file names in its
   *  first item (Unix seconds), 0 when the answer had no such item. */
  uint32_t fileTime() const { return fileTime_; }

 private:
  // A byte outside the items: "[", "]", "," or white space.
  bool outside(char c) {
    if (c == ' ' || c == '\n' || c == '\r' || c == '\t') return true;
    if (closed_) return false;                    // nothing may follow the list
    if (!opened_) {                               // the list must start with "["
      opened_ = c == '[';
      return opened_;
    }
    // An item may come first or after a comma; a comma or "]" after an item.
    const bool itemNext = items_ == 0 || expectItem_;
    if (c == ']' && !expectItem_) closed_ = true;
    else if (c == ',' && !itemNext) expectItem_ = true;
    else if (c == '{' && itemNext) { depth_ = 1; length_ = 0; store(c); }
    else return false;
    return true;
  }
  // A byte inside an item: kept, and the end of the item is found.
  bool inside(char c) {
    store(c);
    if (inString_) {
      if (escape_) escape_ = false;
      else if (c == '\\') escape_ = true;
      else if (c == '"') inString_ = false;
      return true;
    }
    if (c == '"') inString_ = true;
    else if (c == '{' || c == '[') { if (++depth_ > 4) return false; }
    else if (c == '}' || c == ']') {
      if (--depth_ == 0) return item();
    }
    return true;
  }
  void store(char c) {
    if (length_ < kCurrencyItemMax) buffer_[length_] = c;
    length_++;
  }
  // A whole item was read: take its rate.
  bool item() {
    items_++;
    expectItem_ = false;
    if (length_ > kCurrencyItemMax) return true;   // too long: skipped
    JsonDocument doc;
    if (deserializeJson(doc, buffer_, length_)) return false;
    int index = -1;
    const JsonObjectConst o = doc.as<JsonObjectConst>();
    // The item about the project's rates file: no pair, only its time.
    if (source_ == CurrencySource::Mono && o[USP_KEY("currencyCodeA")].isNull() &&
        o[USP_KEY("t")].is<uint32_t>()) {
      fileTime_ = o[USP_KEY("t")].as<uint32_t>();
      return true;
    }
    const ItemResult r = source_ == CurrencySource::Privat ? privatItem(o, rates_, index) :
                         source_ == CurrencySource::Mono ? monoItem(o, rates_, index) :
                                                           nbuItem(o, rates_, index);
    if (r != ItemResult::Taken) return r == ItemResult::Skipped;
    if (seen_ & (1u << index)) return false;       // the same currency twice
    seen_ |= uint8_t(1u << index);
    return true;
  }
  CurrencySource source_;
  CurrencyRates rates_;
  char buffer_[kCurrencyItemMax];
  uint32_t fileTime_ = 0;
  uint16_t length_ = 0, items_ = 0;
  uint8_t depth_ = 0, seen_ = 0;
  bool opened_ = false, closed_ = false, expectItem_ = false;
  bool inString_ = false, escape_ = false, failed_ = false;
};

// How old the rates are.
enum class RatesAge : uint8_t { Fresh, Stale, Expired };
constexpr uint32_t kRatesFreshMs = 3UL * 3600 * 1000;    // up to 3 hours: as is
// Older rates are marked as old and stay on the screen (owner's choice of
// 2026-12-23): RatesAge::Expired only means that no rates came yet.
// Rates of the project's file count as old only after a day. GitHub starts
// scheduled jobs when it has free servers, not on time: over 11 days of
// December 2026 the jobs of this project started about 6 times a day, with
// pauses of up to 12 hours between two starts (docs/MONOBANK_RATES_FILE.md).
// A day leaves that pause twice over; the bottom line shows the time of the
// rates all the while.
constexpr uint32_t kRatesFileFreshMs = 24UL * 3600 * 1000;
/**
 * The age class of rates.
 *
 * @param ageMs     how long ago the rates were collected, milliseconds.
 * @param fromFile  true for rates of the project's file (monoFromFile()).
 */
inline RatesAge ratesAge(uint32_t ageMs, bool fromFile = false) {
  return ageMs < (fromFile ? kRatesFileFreshMs : kRatesFreshMs) ? RatesAge::Fresh
                                                                : RatesAge::Stale;
}

// Wait before the next request: an hour after a good answer, 10 minutes
// after a failure, an hour when the source asks to slow down (403/429).
inline uint32_t currencyDelay(bool ok, int status) {
  if (ok) return 3600000UL;
  return status == 403 || status == 429 ? 3600000UL : 600000UL;
}

// A rate for the screen: "45.45" (2 decimals) or "45.2412" (4 decimals).
inline void formatRate(int32_t rate, int decimals, char (&out)[12]) {
  const int32_t scale = decimals == 2 ? 100 : 1;
  const int32_t value = decimals == 2 ? (rate + 50) / scale : rate;
  const int32_t unit = decimals == 2 ? 100 : 10000;
  USP_SNPRINTF(out, sizeof(out), "%ld.%0*ld", long(value / unit), decimals, long(value % unit));
}

}  // namespace uspmini
