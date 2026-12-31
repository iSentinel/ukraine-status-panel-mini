#pragma once
// The world that the panel sees in the screen picture test
// (tests/test_screens.py): the time, the Wi-Fi and the data that the
// services would have sent. fake_world.cpp gives the real screen code its
// clock (src/Clock.h), network (src/Net.h) and service data
// (uspmini::MiniClient, src/MiniClient.h) from `world`. Each case of
// tests/screen_cases.cpp starts from a new FakeWorld and changes only what
// it is about. Never on target include paths.
#include <Arduino.h>   // first, as in the firmware: the chip and millis()

#include <ctime>
#include <string>

#include "MiniClient.h"
#include "MiniPowerStats.h"
#include "config.h"

/** millis() at the start of each case: the panel has worked for 10 hours,
 *  so "a while ago" times stay above zero. */
constexpr unsigned long kStartMillis = 10UL * 3600 * 1000;

/** The time, the network and the last answers of all services. */
struct FakeWorld {
  FakeWorld();   // a usual winter afternoon in Kyiv, see fake_world.cpp
  /** The answers of the services that belong to a day, for the day of
   *  `now`: forecasts, the outage plan, fuel prices and the sports files. */
  void newDay();

  unsigned feedConfigurations = 0;
  unsigned serviceCalls = 0;
  bool alertCheckSoon = false;   // the next alert check is about to start

  // ---- clock and network ----
  time_t now = 1797423900;               // 16.12.2026 12:25:00 UTC, 14:25 in Kyiv
  bool clockSet = true;                  // false: the clock was never set
  bool clockConfirmed = true;            // false: no time server answered lately
  bool night = false;                    // the night mode is on now
  std::string zone = DEFAULT_TZ_POSIX;   // the main time zone (settings)
  bool wifi = true;
  uint32_t ip = 0xC0A80139;              // 192.168.1.57; 0 without Wi-Fi

  // ---- alerts (src/MiniAlertState.h, src/MiniRegionalState.h) ----
  uspmini::Alert alert = uspmini::Alert::Clear;   // Kyiv
  uspmini::RegionalDisplay regional = uspmini::RegionalDisplay::Clear;   // other regions
  uint8_t threats = 0;                   // uspmini::ThreatBits of the alert
  uint8_t alertSkips = 0;                // checks in a row without memory; read
                                         // when the panel takes its settings
  uspmini::NearestTarget nearest{};      // kind 0: no target known
  bool alertSeen = true;                 // a check was answered since the start
  unsigned long alertFailsFrom = 0;      // millis() of the last answer before
                                         // the checks began to fail; 0: they work

  // ---- weather of the main place, the second place and the air ----
  bool weatherSeen = true;               // a forecast came at least once
  bool weatherFresh = true;              // and it is young enough to show
  unsigned long weatherAt = kStartMillis - 7 * 60 * 1000;   // millis() when it came
  bool weatherFails = false;             // the last request failed
  uspmini::Weather weather;
  bool weather2Fresh = true;
  uspmini::Weather weather2;
  bool airKnown = false;
  bool airOld = false;                   // the air values are older than 3 hours
  uspmini::Air air{};

  // ---- exchange rates, crypto and fuel ----
  bool ratesKnown = true;
  uspmini::CurrencyRates rates;          // bank rates; see nbuRates() of the cases
  uspmini::RatesAge ratesAge = uspmini::RatesAge::Fresh;
  unsigned long ratesAt = kStartMillis - 20 * 60 * 1000;   // millis() when they came
  uspmini::CryptoRates crypto;           // prices of the chosen coins, in slot order
  uspmini::RatesAge cryptoAge = uspmini::RatesAge::Fresh;
  unsigned long cryptoAt = kStartMillis - 40 * 1000;       // millis() when they came
  bool fuelKnown = true;
  uspmini::FuelPrices fuel;

  // ---- Formula 1 calendar (src/MiniSports.h) ----
  bool sportsKnown = true;
  uspmini::SportsSchedule sports;        // two weekends, see fake_world.cpp
  uspmini::F1Tables f1;                  // a race result and the standings
  uspmini::FootballBoard football;       // four matches and a league table

  // ---- alert map (src/MiniAlertMap.h) ----
  bool mapKnown = true;
  uspmini::AlertMap map;                 // no alerts; the cases note them
  unsigned long mapAt = kStartMillis - 5 * 1000;   // millis() when it came
  bool kindsKnown = true;
  unsigned long kindsAt = kStartMillis - 65 * 1000;   // millis() when they came
  uspmini::AreaKinds kinds;              // threats of the regions, for the signs

  // ---- power: outage plan, Shelly voltage and SvitloBot ----
  uspmini::PowerSnapshot power;          // plan of today and tomorrow
  uspmini::ShellyStatus shelly;          // a reading comes every 15 seconds
  uint8_t shellyFails = 0;               // failed readings in a row
  uspmini::Mains mains = uspmini::Mains::On;   // what the panel believes
  uint32_t mainsMinutes = 192;           // how long the mains is in this state
  bool mainsSeen = false;                // the panel saw this state begin
  unsigned long svitlobotSentAt = kStartMillis - 2 * 60 * 1000;   // last report
  int svitlobotStatus = 200;             // HTTP answer to it
  bool sourceChecked = true;             // the Shelly or ping device was checked
  unsigned long sourceCheckedAt = kStartMillis - 12 * 1000;   // its last check

  uspmini::PowerStats powerStats;        // totals of the event history

  // ---- other ----
  std::string updateVersion;             // a newer firmware on GitHub, "" for none
  uint32_t revision = 1;                 // primary weather/other data change
  uint32_t weather2Revision = 1;         // independent second-city data change
};

/** The outage plan an operator has published at `now`: the same hours every
 *  day, one of them from 21:00 and one from 2:00. */
uspmini::PowerSnapshot outagePlan(time_t now);

/** The one world of the test program. */
extern FakeWorld world;
