// Stand-ins for the clock, the Wi-Fi and the services of the panel, for the
// screen picture test (tests/test_screens.py). The real screen code asks
// them what to show; they answer from `world` (fake_world.h). Only what the
// screens read is here. Never part of the firmware.
#include "fake_world.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Clock.h"
#include "ESP8266WiFi.h"
#include "LittleFS.h"
#include "Net.h"
#include "SunTimes.h"

// The objects of the Arduino core that the settings code uses
// (tests/host_settings).
HostSerial Serial;
HostWiFi WiFi;
HostEsp ESP;
HostFs LittleFS;

FakeWorld world;

namespace {

using namespace uspmini;

/** Write the dates of the forecast, today's first, as "16.12". */
void forecastDates(Weather& w, time_t now) {
  Civil date = kyivDay(int64_t(now));
  for (Day& day : w.days) {
    std::snprintf(day.date, sizeof(day.date), "%02u.%02u", unsigned(date.d) % 100u,
                  unsigned(date.m) % 100u);
    date = nextDay(date);
  }
}

/** Weather of Kyiv: light snow, and five days of forecast. */
Weather kyivWeather(time_t now) {
  Weather w;
  w.temp = -2.4f;
  w.feels = -6.8f;
  w.humidity = 84;
  w.wind = 4.6f;
  w.code = 71;   // light snow
  w.days[0] = {-1, -6, 71};
  w.days[1] = {1, -5, 3};   // cloudy
  w.days[2] = {3, -1, 61};  // light rain
  w.days[3] = {-4, -11, 73};  // snow
  w.days[4] = {-12, -20, 0};  // clear and cold: the widest numbers
  forecastDates(w, now);
  return w;
}

/** Weather of the second place: fog, a little above zero. */
Weather secondWeather(time_t now) {
  Weather w;
  w.temp = 1.2f;
  w.feels = -2.5f;
  w.humidity = 91;
  w.wind = 3.1f;
  w.code = 45;   // fog
  w.days[0] = {2, -1, 45};
  w.days[1] = {4, 0, 61};
  w.days[2] = {5, 1, 3};
  w.days[3] = {12, 7, 61};
  w.days[4] = {25, 14, 0};
  forecastDates(w, now);
  return w;
}

/** PrivatBank card rates of USD and EUR; PrivatBank gives no PLN. */
CurrencyRates bankRates() {
  CurrencyRates r;
  r.rows[0] = {RateKind::BuySell, 417000, 422500};   // 41.70 and 42.25 hryvnias
  r.rows[1] = {RateKind::BuySell, 486000, 492500};
  return r;
}

/** Prices of BTC, ETH and SOL (the default coins), in US cents. */
CryptoRates coinPrices() {
  CryptoRates c;
  c.units[0] = 9876543;   // 98765.43
  c.units[1] = 345678;
  c.units[2] = 18765;
  return c;
}

/** Prices of all six chains, collected three hours ago, and the average
 *  price of Ukraine of today (its time is the start of the day, as in
 *  fuel-average.json), in kopecks. */
FuelPrices fuelPrices(time_t now) {
  constexpr int kChains = 6;   // the chains, without the average row
  static const uint16_t kPrices[kChains][kFuelKinds] = {
      {6299, 5899, 3599}, {6349, 5949, 3649}, {6199, 5799, 3499},
      {6099, 5699, 3399}, {6249, 5849, 0},    {6149, 5749, 3449}};
  FuelPrices f;
  f.at = uint32_t(now - 3 * 3600);
  for (int chain = 0; chain < kChains; ++chain) {
    f.chainAt[chain] = f.at;
    std::memcpy(f.price[chain], kPrices[chain], sizeof(kPrices[chain]));
  }
#if USP_MINI_FUEL_AVERAGE
  static const uint16_t kAverage[kFuelKinds] = {6235, 5835, 3525};
  f.chainAt[kFuelAverage] = uint32_t(now - now % 86400);
  std::memcpy(f.price[kFuelAverage], kAverage, sizeof(kAverage));
#endif
  return f;
}

/** One race weekend into `out`: its name, round and sessions. */
void raceWeekend(SportsWeekend& out, const char* name, uint8_t round,
                 const SportsSession* kinds, const uint32_t* starts, uint8_t count) {
  strlcpy(out.name, name, sizeof(out.name));
  out.round = round;
  out.count = count;
  for (uint8_t i = 0; i < count; ++i) {
    out.kind[i] = uint8_t(kinds[i]);
    out.start[i] = starts[i];
  }
}

/** A calendar collected two hours ago: a usual weekend that starts in two
 *  days and a sprint weekend a week later (times in UTC). */
SportsSchedule raceCalendar(time_t now) {
  using K = SportsSession;
  static const K kUsual[] = {K::Practice1, K::Practice2, K::Practice3, K::Qualifying, K::Race};
  static const K kSprint[] = {K::Practice1, K::SprintQualifying, K::Sprint, K::Qualifying, K::Race};
  const uint32_t day = 86400, start = uint32_t(now) + 2 * day + 5 * 3600;   // Fri 17:25 UTC
  const uint32_t usual[] = {start, start + 4 * 3600, start + day, start + day + 4 * 3600,
                            start + 2 * day + 3 * 3600};
  const uint32_t first = start + 7 * day;
  const uint32_t sprint[] = {first, first + 4 * 3600, first + day, first + day + 4 * 3600,
                             first + 2 * day + 3 * 3600};
  SportsSchedule s;
  s.at = uint32_t(now - 2 * 3600);
  s.count = 2;
  raceWeekend(s.weekend[0], "Bahrain GP", 1, kUsual, usual, 5);
  raceWeekend(s.weekend[1], "Saudi Arabian GP", 2, kSprint, sprint, 5);
  return s;
}

/** A table of the sports screen into `out`, one name and value a row. */
void fillTable(SportsTable& out, const char* title, const char* const (*rows)[2], uint8_t count) {
  strlcpy(out.title, title, sizeof(out.title));
  out.count = count;
  for (uint8_t i = 0; i < count; ++i) {
    strlcpy(out.rows[i].name, rows[i][0], sizeof(out.rows[i].name));
    strlcpy(out.rows[i].value, rows[i][1], sizeof(out.rows[i].value));
  }
}

/** Formula 1 tables with made-up results, collected two hours ago. */
F1Tables raceTables(time_t now) {
  static const char* const kRace[][2] = {{"Norris", "1:26:07.469"}, {"Verstappen", "+12.594"},
      {"Leclerc", "+23.279"}, {"Hulkenberg", "+1 lap"}, {"Antonelli", "+1 lap"}};
  static const char* const kDrivers[][2] = {{"Norris", "423"}, {"Verstappen", "421"},
      {"Piastri", "410"}, {"Russell", "319.5"}, {"Leclerc", "242"}};
  static const char* const kTeams[][2] = {{"McLaren", "833"}, {"Mercedes", "469"},
      {"Red Bull", "451"}, {"Ferrari", "398"}, {"Aston Martin", "89"}};
  F1Tables t;
  t.at = uint32_t(now - 2 * 3600);
  fillTable(t.race, "Abu Dhabi GP", kRace, 5);
  fillTable(t.drivers, "2026", kDrivers, 5);
  fillTable(t.teams, "2026", kTeams, 5);
  return t;
}

/** A football board with made-up matches: two are over, one has begun and
 *  one is planned; and a league table. */
FootballBoard footballBoard(time_t now) {
  static const char* const kTable[][2] = {{"Arsenal", "18"}, {"Bayern Munich", "15"},
      {"Paris SG", "13"}, {"Shakhtar", "12"}, {"Real Madrid", "12"}};
  static const struct { int hours; const char* home; const char* away; int a, b; } kMatches[] = {
      {-26, "Shakhtar", "Milan", 2, 1}, {-23, "Real Madrid", "Leverkusen", 10, 0},
      {-1, "Dynamo Kyiv", "Bayern", -1, -1}, {30, "Barcelona", "Paris SG", -1, -1}};
  FootballBoard b;
  b.at = uint32_t(now - 3600);
  fillTable(b.table, "2026/27", kTable, 5);
  for (const auto& m : kMatches) {
    FootballMatch& out = b.matches[b.count++];
    out.start = uint32_t(now + m.hours * 3600);
    strlcpy(out.home, m.home, sizeof(out.home));
    strlcpy(out.away, m.away, sizeof(out.away));
    out.over = m.a >= 0;
    if (out.over) { out.goals[0] = uint8_t(m.a); out.goals[1] = uint8_t(m.b); }
  }
  return b;
}

/** Write `count` intervals of [start, end) minutes and their kinds into `day`. */
void fillDay(PowerDay& day, Civil date, const PowerInterval* slots, uint8_t count) {
  day.date = dateId(date);
  day.count = count;
  for (uint8_t i = 0; i < count; ++i) day.slots[i] = slots[i];
}

/** The local time of `zone` (a POSIX TZ rule) at world.now. The main zone is
 *  set back afterwards, as the panel keeps it for the whole firmware. */
void localTime(const char* zone, tm& out) {
  setenv("TZ", zone, 1);
  tzset();
  localtime_r(&world.now, &out);
  setenv("TZ", world.zone.c_str(), 1);
  tzset();
}

}  // namespace

/** An outage plan of today and tomorrow, as an operator publishes it. Today
 *  the power is off from 13:00 to 16:30, so at 14:25 an outage goes on. */
uspmini::PowerSnapshot outagePlan(time_t now) {
  using S = PowerSlot;
  static const PowerInterval kToday[] = {
      {0, 120, S::NotPlanned},   {120, 330, S::Off},  {330, 780, S::NotPlanned},
      {780, 990, S::Off},        {990, 1050, S::Possible},
      {1050, 1260, S::NotPlanned}, {1260, 1440, S::Off}};
  static const PowerInterval kTomorrow[] = {
      {0, 60, S::Off},  {60, 540, S::NotPlanned}, {540, 750, S::Off},
      {750, 1200, S::NotPlanned}, {1200, 1410, S::Off}, {1410, 1440, S::NotPlanned}};
  PowerSnapshot s;
  const Civil today = kyivDay(int64_t(now));
  fillDay(s.today, today, kToday, sizeof(kToday) / sizeof(kToday[0]));
  fillDay(s.tomorrow, nextDay(today), kTomorrow, sizeof(kTomorrow) / sizeof(kTomorrow[0]));
  s.snapshotAt = s.operatorAt = int64_t(now) - 300;   // asked five minutes ago
  s.fresh = s.matchingSummary = s.reportedPlan = true;
  return s;
}

FakeWorld::FakeWorld() {
  newDay();
  air = {38, 21.5f};   // moderate air: a yellow word when shown
  rates = bankRates();
  crypto = coinPrices();
  shelly.count = 3;
  shelly.volts[0] = 229.4f;
  shelly.volts[1] = 231.2f;
  shelly.volts[2] = 226.7f;
}

void FakeWorld::newDay() {
  weather = kyivWeather(now);
  weather2 = secondWeather(now);
  fuel = fuelPrices(now);
  sports = raceCalendar(now);
  f1 = raceTables(now);
  football = footballBoard(now);
  power = outagePlan(now);
}

// ---- the C library clock ------------------------------------------------
// The screens also read the time with time() (the power page and the age of
// the fuel prices). This program's own time() is used instead of the C
// library one, so they see the same fixed moment as everything else.
extern "C" time_t time(time_t* out) noexcept {
  if (out) *out = world.now;
  return world.now;
}

// ---- src/Clock.h --------------------------------------------------------
bool clockSynced() { return world.clockSet; }
bool clockTrusted() { return world.clockSet && world.clockConfirmed; }
bool clockNightActive() { return world.night; }

bool clockNow(tm& out) {
  if (!world.clockSet) return false;
  localTime(world.zone.c_str(), out);
  return true;
}

bool clockNowIn(const char* posix, tm& out) {
  if (!posix || !posix[0] || !world.clockSet) return false;
  localTime(posix, out);
  return true;
}

// Sunrise and sunset at the weather place, worked out by the real code
// (src/SunTimes.cpp), as src/Clock.cpp does it.
bool clockSunToday(const ClockSettings& c, SunTimes& out) {
  tm local, utc;
  if (!clockNow(local) || (c.lat == 0.0f && c.lon == 0.0f)) return false;
  gmtime_r(&world.now, &utc);
  out = sunTimes(c.lat, c.lon, local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
                 sunUtcOffsetMin(local, utc));
  return true;
}

// ---- src/Net.h ----------------------------------------------------------
bool netConnected() { return world.wifi; }
uint32_t netIPv4() { return world.wifi ? world.ip : 0; }
int netRSSI() { return world.wifi ? -60 : 0; }   // a good signal; 0 without Wi-Fi

// ---- src/Platform.h -----------------------------------------------------
// The lowest free memory since the start, for the diagnostics screen: a
// fixed value, so its picture is the same on every run.
void platformLows(uint32_t& heap, uint32_t& blk) {
  heap = 30000;
  blk = 20000;
}
