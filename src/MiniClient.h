#pragma once
#include <memory>
#include "MiniAlertState.h"
#include "MiniAlertSkip.h"
#include "MiniLinkWatch.h"
#include "MiniFailSteps.h"
#include "WaitingClients.h"   // Room: free memory
#include "MiniAlertSuccess.h"
#include "MiniSourceFails.h"
#include "MiniData.h"
#include "MiniWeatherRevision.h"
#include "MiniAir.h"
#include "MiniFuel.h"
#include "MiniSports.h"
#include "MiniSportsTables.h"
#include "MiniAlertMapStore.h"
#include "MiniAlertRelay.h"
#include "MiniRegionalState.h"
#include "MiniAlertSource.h"
#include "MiniBallisticReport.h"
#include "MiniRegionalTargets.h"
#include "MiniPowerView.h"
#include "MiniPowerPoll.h"
#include "MiniPowerBudget.h"
#include "MiniShelly.h"
#if !defined(USP_MINI_POWER) || USP_MINI_POWER
#include "MiniPowerHistory.h"
#endif
#include "MiniSvitlobot.h"
#include "MiniUpdateCheck.h"
#include "MiniPollPolicy.h"
#include "MiniCryptoRates.h"
#include "MiniTlsAdmission.h"
#include "MiniDiag.h"   // USP_MINI_DIAG_REPORTS
#include "TrustRef.h"

namespace uspmini {
struct PowerRuntime;
struct FetchDiag {
  int status = 0;
  int tls = 0;
  int bodyResult = 0;
  uint16_t bodyBytes = 0;
  uint16_t rx = 0;
  uint32_t elapsedMs = 0;
  uint32_t handshakeMs = 0;
};
/**
 * The second weather place and its last forecast (MiniClient::setWeather2).
 * Kept in memory only while the screen of the second place is shown.
 */
struct SecondWeather {
  Weather data;                    // the last good forecast
  float lat=0, lon=0;
  uint32_t id=0;                   // GeoNames ID of the place (0: typed by hand)
  bool tried=false;                // asked at least once
  bool seen=false;                 // `data` holds a good forecast
  mutable bool expired=false;      // `data` is too old to show
  uint32_t at=0, good=0;           // millis() of the last request and the last good one
  uint32_t delay=0;                // wait before the next request, ms
  uint8_t errors=0;                // requests in a row that failed
  uint16_t rx=4096;                // grows when a TLS record does not fit
  FetchDiag diag;                  // details of the last request
  const char* error="not checked"; // "" after a good answer, else a short reason
};
// Room for the "ETag" of a list: siren.pp.ua sends 66 characters.
constexpr size_t kListTagSize=72;

class MiniClient {
 public:
  void setWeatherLocation(float lat, float lon, uint32_t id,uint8_t days);
  /** Turn weather downloads on or off (off while the weather screen is hidden). */
  void setWeatherEnabled(bool enabled) {
    weatherEnabled_=enabled;
    if(!enabled)sourceFails_.forgetPause(Source::Weather);
  }
  bool weatherEnabled() const { return weatherEnabled_; }
  /** Energy saving (MiniSaving.h): ask for the weather and the crypto
   *  prices half as often. Nothing else changes, the alerts least of all. */
  void setSaving(bool saving) { saving_=saving; }
  void setAlertsEnabled(bool enabled);   // false: alerts are not fetched or shown
  void service();
  void setPower(bool enabled,const char* op,const char* group);
  bool powerEnabled() const { return powerEnabled_; }
  PowerViewState powerState() const;
  const PowerSnapshot* power() const;
  const char* powerError() const { return powerError_; }
  // Details of the last power schedule request, for /api/status.
  FetchDiag powerDiag() const;
  TlsAdmission powerAdmission() const;
#if !defined(USP_MINI_POWER) || USP_MINI_POWER
  // The backup source of the schedule: its last error and last request.
  const char* powerBackupError() const;
  FetchDiag powerBackupDiag() const;
#endif
  bool powerAllocated() const { return powerRuntime_!=nullptr; }
  uint32_t powerRevision() const { return powerRevision_; }
  void setAlertRegion(uint16_t region);
  /** One district of the region: its NEPTUN key ("" = the whole region)
   *  and its name for the screen. */
  void setAlertDistrict(const char* key,const char* name);
  const char* alertDistrict() const { return alertDistrict_; }
  const char* alertDistrictName() const { return alertDistrictName_; }
  uint16_t alertRegion() const { return regional_.region(); }
  bool regionalMode() const { return alertRegion()!=31; }
  /** The server that the alert checks use now. */
  AlertServer alertServer() const { return source_.server(); }
  RegionalDisplay regionalDisplay() const;
  Alert alert() const;
  /** The same by the panel's own alert checks only, without the relay. The
   *  rules that keep the way free for these checks go by it. */
  Alert ownAlert() const;
#if USP_MINI_ALERT_RELAY
  /**
   * A level from the owner's alert relay for the place watched now. The
   * state is asked for at once, so that the join sees every alert, also one
   * that the next frame takes back before the screen is drawn.
   */
  void noteRelay(RegionalEvidence level) {
    if(!relay_)return;
    relay_->note(level,millis());
    (void)regionalDisplay();
  }
  /** Join what `relay` says with the own checks; nullptr: no relay. */
  void useRelay(RelayVoice* relay) { relay_=relay; }
#endif
  /** ThreatBits of the alert shown now: Kyiv causes, or (regional mode,
   *  USP_MINI_TARGETS) kinds of targets inside the region; 0 when unknown. */
  uint8_t threats() const;
  /** Kinds of missiles not yet placed in any region by NEPTUN, during their
   *  first minute (regional mode); 0 otherwise. They colour the screen as a
   *  possible danger but are not named as a cause. */
  uint8_t unplacedThreats() const;
  /** Kinds of targets in the region for the alert colour: like threats(),
   *  but also during a yellow-level report (whose screen names no cause). */
  uint8_t colourTargets() const;
  /** A fresh NEPTUN report of the red or the yellow level. */
  bool regionalReported() const;
  bool weatherFresh() const;
  const Weather& weather() const { return weather_; }
  const char* alertError() const { return alertError_; }
  const char* weatherError() const { return weatherError_; }
  uint32_t revision() const { return weatherRevisions_.all(); }
  uint32_t weatherViewRevision(bool second, bool combined) const {
    return weatherRevisions_.forView(second, combined);
  }
  const FetchDiag& alertDiag() const { return alertDiag_; }
  /** The most an alert check started later than planned since the start,
   *  in ms: how long other work kept the alerts waiting. */
  uint32_t alertLateMaxMs() const { return alertLateMaxMs_; }
  /** How late the next alert check is right now, in ms (0: not yet due,
   *  alerts off or none checked yet). Shows a check that is still waiting. */
  uint32_t alertLateNowMs() const;
  /** How many alert checks started since boot: shows that checks ran. */
  uint32_t alertChecks() const { return alertChecks_; }
  /** The last valid alert answer: when it came and how many came since
   *  boot (MiniAlertSuccess.h, review A02). */
  const AlertSuccess& alertSuccess() const { return alertSuccess_; }
#if USP_MINI_DIAG_REPORTS
  /** Alert checks not sent for lack of memory since the start. */
  uint32_t alertMemorySkips() const { return alertMemorySkips_; }
#endif
  /** The last alert check that was not sent for lack of memory. */
  const AlertSkip& alertSkip() const { return alertSkip_; }
  /** How often each other source failed since boot, and the pauses of the
   *  sources that do not answer now (MiniSourceFails.h). */
  const SourceFails& sourceFails() const { return sourceFails_; }
  static const LinkWatch& linkWatch();   // connections that work only partly
  static const FailSteps& failSteps();   // where the failed requests ended
  /** TLS receive buffer of the next alert check, bytes. */
  uint16_t alertRx() const { return alertRx_; }
  bool alertsEnabled() const { return alertsEnabled_; }
  /** True when the last alert check was not sent for lack of memory. */
  bool alertStarved() const { return alertRetry_.skips > 0; }
  /** The same for the last two or more in a row. One alone passes by itself,
   *  for example when the web page was just opened in several tabs. */
  bool alertStarvedAgain() const { return alertRetry_.skips > 1; }
  /**
   * True when a home network step that takes at most `worstMs` (even when
   * the other side hangs) ends before the next alert check. Used by the
   * MQTT report (MiniMqtt.h), the same rule as for Shelly and SvitloBot.
   */
  bool lanStepFits(uint32_t worstMs) const;
#if defined(ARDUINO_ARCH_ESP8266)
  const WeatherAdmission& weatherAdmission() const { return weatherAdmission_; }
#endif
  const FetchDiag& weatherDiag() const { return weatherDiag_; }
  bool weatherSeen() const { return weatherSeen_; }
  /**
   * Set the second weather place. It is asked only in a free network
   * window, after the alerts and the main weather, never during an alert.
   *
   * @param enabled false: no second place, nothing is downloaded or kept.
   * @param lat,lon coordinates of the place.
   * @param id      its GeoNames ID (0 when typed by hand).
   */
  void setWeather2(bool enabled,float lat,float lon,uint32_t id);
  /** State of the second weather place, or nullptr when it is off or the
   *  panel had no memory for it (see weather2NoMemory()). */
  const SecondWeather* weather2() const { return weather2_.get(); }
  /** How many requests for the second place started since the panel
   *  started. It does not grow while none is sent (during an alert). */
  uint32_t weather2Requests() const { return weather2Requests_; }
  /** True while memory for the second place could not be taken. */
  bool weather2NoMemory() const { return weather2NoMemory_; }
  /** True while the second place has a forecast young enough to show. */
  bool weather2Fresh() const;
  /** Ask for the air quality of the weather place while `enabled`
   *  (MiniAir.h). It is asked only while the weather is downloaded too. */
  void setAir(bool enabled);
  /** The last air quality values, or nullptr when there are none: switched
   *  off or no good answer yet. Values without a good answer for 3 hours
   *  stay, and airOld() is then true. */
  const Air* air() const { return airKnown_?&air_:nullptr; }
  /** True when the air values are more than 3 hours old: shown as old. */
  bool airOld() const { return airOld_; }
  /** "" after a good answer, "disabled" when off, else a short reason. */
  const char* airError() const { return airError_; }
  /** Details of the last air quality request: HTTP code, TLS error, body
   *  size and times (all 0 before the first request). */
  const FetchDiag& airDiag() const { return airDiag_; }
  /** The hour the last air answer was about ("2026-12-15T13:00"), also when
   *  its values were refused; "" before the first answer. */
  const char* airTime() const { return airTime_; }
  /** Seconds since the last good air quality answer (0 when there is none). */
  uint32_t airAgeSec() const { return airKnown_?(millis()-airGood_)/1000:0; }
#if USP_MINI_FUEL
  /** Download the fuel price files (MiniFuel.h) for the chosen rows
   *  `list` (bits of the "miniFuel" setting); 0 switches them off. */
  void setFuel(uint8_t list);
  /** The last prices read, or nullptr when there are none. How old they
   *  are is told by their own time: see uspmini::fuelAge(). `at` is the
   *  time of the newest file read. */
  const FuelPrices* fuel() const { return fuel_.at?&fuel_:nullptr; }
  /** Grows each time new prices come or go, so the screen redraws. */
  uint32_t fuelRevision() const { return fuelRevision_; }
  /** Why the last request failed ("" after a good one): of the first
   *  chosen file that failed, else of the first chosen file. */
  const char* fuelError() const { return fuelFeeds_[fuelShown()].error; }
  /** HTTP code of the last request of that same file (0: none yet). */
  int fuelStatus() const { return fuelFeeds_[fuelShown()].status; }
#if USP_MINI_FUEL_AVERAGE
  /** Independent evidence of the average row, including cached data age. */
  FuelAverageReceipt fuelAverageReceipt() const {
    static_assert(kFuelFiles[1].mask == kFuelAverageMask, "average file index");
    const auto& feed = fuelFeeds_[1];
    return {bool(fuelList_ & kFuelAverageMask), feed.tried,
            feed.tried && textEmpty(feed.error), feed.status,
            feed.made, fuel_.chainAt[kFuelAverage]};
  }
#endif
#endif
#if USP_MINI_SPORTS
  /**
   * Download the files of the sports screen that its `views` need
   * (MiniSportsTables.h); 0: the screen is off.
   *
   * @param football the competition of the football views (uspmini::Football).
   */
  void setSports(uint8_t views, uint8_t football);
  /** The last calendar read, or nullptr when there is none. How old it is
   *  is told by its own time: see uspmini::sportsAge(). */
  const SportsSchedule* sports() const { return sports_.get(); }
  /** The last Formula 1 tables and football board read, or nullptr. */
  const F1Tables* f1Tables() const { return f1Tables_.get(); }
  const FootballBoard* football() const { return football_.get(); }
  /** Grows each time a file comes or goes, so the screen redraws. */
  uint32_t sportsRevision() const { return sportsRevision_; }
  /** Why the last request of this file failed ("" after a good one,
   *  "disabled" while no view needs it). */
  const char* sportsError(SportsFile file=SportsFile::Calendar) const {
    return sportsFeeds_[int(file)].error;
  }
  /** HTTP code of the last request of this file (0: none yet). */
  int sportsStatus(SportsFile file=SportsFile::Calendar) const {
    return sportsFeeds_[int(file)].status;
  }
#if USP_SPORTS_CUSTOM
  /** Device-check builds only (docs/SPORTS.md): calendar requests that
   *  have ended so far, good or not (a request the memory check refused
   *  counts too), and milliseconds since the last one ended. The second
   *  means nothing while the first is 0. */
  uint32_t sportsTries() const { return sportsTries_; }
  uint32_t sportsSinceMs() const { return millis()-sportsFeeds_[0].at; }
  /** Certificates the next calendar request loads: "x1" or "full". */
  const char* sportsTrust() const { return weatherTrustName(sportsFeeds_[0].trust.profile()); }
#endif
#endif
#if USP_MINI_ALERT_MAP
  /** Collect the alerts of all regions (MiniAlertMap.h) while `enabled`. */
  void setAlertMap(bool enabled);
  // The last levels of all regions and their age (AlertMapStore).
  const AlertMap* alertMap() const { return mapStore_.levels(); }
  uint32_t alertMapAgeMs() const { return mapStore_.ageMs(millis()); }
  bool alertMapFresh() const { return mapStore_.fresh(millis()); }
  uint32_t alertMapRevision() const { return mapStore_.revision(); }
  /** Why the last list was not taken ("" after a good list). */
  const char* alertMapError() const { return mapError_; }
  /** HTTP code of the map's own last request (0: none yet). */
  int alertMapStatus() const { return mapStatus_; }
  /** Collect the kinds of targets of all regions too, for the map, and the
   *  places of the targets in the area `enlarged` (mapArea(); 0: none). */
  void setMapKinds(bool enabled,uint8_t enlarged=0);
  // The last kinds of all regions and their age (MapKindsStore).
  const AreaKinds* mapKinds() const { return kindsStore_.fresh(millis()); }
  uint32_t mapKindsAgeMs() const { return kindsStore_.ageMs(millis()); }
  uint32_t mapKindsRevision() const { return kindsStore_.revision(); }
  /** Why the last target list gave the map no kinds ("" after a good one). */
  const char* mapKindsError() const { return kindsError_; }
#endif
#if USP_MINI_SHELLY
  /** Read the voltage from the Shelly at `host` (IPv4) while `enabled`. */
  void setShelly(bool enabled,const char* host,uint8_t type,uint8_t phase);
  const ShellyStatus& shelly() const { return shelly_; }
  ShellyView shellyView() const;
  uint32_t shellyRevision() const { return shellyRevision_; }
  const char* shellyError() const { return shellyError_; }
  /** Failed readings in a row (0 after a good one), for the diagnostics. */
  uint8_t shellyFails() const { return shellyFails_; }
#else
  // Built without Shelly support: nothing is asked and nothing is shown.
  void setShelly(bool,const char*,uint8_t,uint8_t) {}
  ShellyView shellyView() const { return ShellyView::Off; }
  uint32_t shellyRevision() const { return 0; }
#endif
#if USP_MINI_TARGETS
  const char* targetsError() const { return targetsError_; }
  /** The search for ballistic missiles during an alert in Kyiv. */
  const BallisticWatch& ballistic() const { return ballistic_; }
#endif
#if USP_MINI_NEAREST
  /** The target closest to the weather place among those NEPTUN tracks at
   *  a known point (MiniNearest.h), during a reported regional alert.
   *  nullptr: none within kNearestMaxKm, no place set, or no recent list. */
  const NearestTarget* nearestTarget() const;
#endif
#if !defined(USP_MINI_POWER) || USP_MINI_POWER
  /**
   * Report the power to SvitloBot (MiniSvitlobot.h).
   * @param mode   SvitlobotMode number; Shelly mode needs a build with Shelly
   *               and a Shelly address (see setShelly())
   * @param key    channel key; an invalid key switches the reports off
   * @param offSec seconds without mains before "no power" (Shelly and Host modes)
   * @param host   IPv4 address of the device to ping (Host mode)
   */
  void setSvitlobot(uint8_t mode,const char* key,uint16_t offSec,const char* host);
  /** What the panel believes about the mains ("Unknown" while switched off). */
  Mains svitlobotMains() const;
  /** Since when the mains is in that state (minutes, and whether exact). */
  const MainsSince& mainsSince() const { return mainsSince_; }
#endif  // USP_MINI_POWER
#if !defined(USP_MINI_POWER) || USP_MINI_POWER
  const PowerHistory& meterHistory() const { return meterHistory_; }
  void compareHost(bool selected) {
    if(selected!=compareHost_){compareHost_=selected;forgetPowerDay();++statusRevision_;}
  }
  /** Save today's measurements when it is time; called from the main loop. */
  void servicePowerDay(bool shown);
  /** Save them at once: the panel restarts in a moment. */
  void savePowerDayNow();
#endif
  uint32_t statusRevision() const { return statusRevision_; }
#if !defined(USP_MINI_POWER) || USP_MINI_POWER
  SvitlobotMode svitlobotMode() const { return svitloMode_; }
  bool hostStartError() const { return hostStartError_; }
  bool hostChecked() const { return hostChecked_; }
  bool hostReply() const { return hostReply_; }
  uint32_t lastSendAt() const { return svitlo_.lastAt(); }
  bool svitlobotEnabled() const { return svitloMode_!=SvitlobotMode::Off; }
  SvitlobotSend svitlobotLast() const { return svitlo_.last(); }
  int svitlobotStatus() const { return svitloStatus_; }
  const char* svitlobotError() const { return svitloError_; }
  /** Reports taken by the service and the failed ones in a row. */
  const SvitlobotSender& svitlobotSender() const { return svitlo_; }
  /** The checks of the mains source (Shelly or ping), for their age. */
  const MainsWatch& mainsWatch() const { return mains_; }
#endif  // USP_MINI_POWER
  /** Newer firmware of this build found on GitHub ("0.4.2"), or "". */
  const char* updateVersion() const { return updateVersion_; }
  /** Look for test versions too (the setting "Get test versions"): the
   *  panel then reads the test list of its board, not the release list. */
  void setBetaUpdates(bool enabled);
  const char* updateError() const { return updateError_; }
  /** Grows each time updateVersion() changes, so the screen redraws it. */
  uint32_t updateRevision() const { return updateRevision_; }
  uint32_t weatherAgeSec() const { return weatherSeen_ ? (millis()-weatherGood_)/1000 : 0; }
#if USP_MINI_CURRENCY
  /**
   * Download exchange rates (MiniCurrency.h) while `enabled`, from the
   * CurrencySource number `source`. Another source forgets the old rates.
   */
  void setCurrency(bool enabled,uint8_t source);
  /** The last good rates, or nullptr when none (none yet, or over a day old). */
  const CurrencyRates* currency() const { return ratesKnown_?&rates_:nullptr; }
  /** How old the last good rates are (only when currency() is not null);
   *  changes together with currencyRevision(). */
  RatesAge currencyAge() const { return ratesShownAge_; }
  /** Seconds since the last good rates came (0 when there are none). */
  uint32_t currencyAgeSec() const { return ratesKnown_?(millis()-ratesAt_)/1000:0; }
  /** Grows each time the rates or their age class change, so the screen redraws. */
  uint32_t currencyRevision() const { return currencyRevision_; }
  const char* currencyError() const { return currencyError_; }
  const FetchDiag& currencyDiag() const { return currencyDiag_; }
#endif
#if USP_MINI_CRYPTO
  void setCrypto(bool enabled,uint32_t mask);
  const CryptoRates* crypto() const { return cryptoAge_ == RatesAge::Expired ? nullptr : &crypto_; }
  RatesAge cryptoAge() const { return cryptoAge_; }
  uint32_t cryptoAgeSec() const { return crypto() ? (millis()-cryptoGoodAt_)/1000 : 0; }
  uint32_t cryptoRevision() const { return cryptoRevision_; }
  const char* cryptoError() const { return cryptoError_; }
  const FetchDiag& cryptoDiag() const { return cryptoDiag_; }
#endif
 private:
  bool lowPriorityReady(uint32_t minBlock=8192) const;
  bool spareResources(uint32_t minBlock) const;
#if USP_MINI_DIAG_REPORTS
  bool serviceDiag(uint32_t now);
#endif
  uint32_t alertSilentMs() const;
  enum : uint8_t { RunCity2=1,RunUpdate=2,RunCurrency=4,RunCrypto=8,
                   RunAir=16,RunFuel=32,RunSports=64 };
  uint8_t backgroundTurn(uint32_t now);
#if USP_MINI_CURRENCY
  inline bool currencyDue(uint32_t now) const;
  void serviceCurrency();
  bool ratesFromFile() const;
  void takeRates(const CurrencyScan& scan,bool fromFile);
  void expireRates(uint32_t now);
#endif
#if USP_MINI_CRYPTO
  inline bool cryptoDue(uint32_t now) const;
  void serviceCrypto();
  void expireCrypto(uint32_t now);
#endif
  inline bool airDue(uint32_t now) const;
  void serviceAir();
  void expireAir(uint32_t now);
  void forgetAir(const char* reason);
#if USP_MINI_FUEL
  int fuelDue(uint32_t now) const;
  void serviceFuel(int file);
  void fuelNewest();
  int fuelShownFile() const;
  // The same; a build with one file needs no search.
  int fuelShown() const { return kFuelFileCount>1?fuelShownFile():0; }
#endif
#if USP_MINI_SPORTS
  int sportsDue(uint32_t now) const;
  bool sportsAllGood() const;
  void serviceSports(int file);
  bool readSportsFile(SportsFile file, JsonVariantConst root);
  void dropSports(SportsFile file);
  void yieldSports();
  void forgetSports(SportsFile file, bool wanted);
#endif
#if USP_MINI_ALERT_MAP
  bool alertMapDue(uint32_t now) const;
  void serviceAlertMap();
  void noteAlertMap(const AlertMap& seen,uint32_t version);
  bool mapKindsDue(uint32_t now) const;
  void serviceMapKinds();
  void finishMapKinds(const AreaKinds& seen,const FetchDiag& diag);
#endif
  void resetAlerts(const char* reason);   // forget all alert data and fetch again
#if USP_MINI_SHELLY
  void serviceShelly();
#endif
  bool fitsBeforeAlert(uint32_t now,uint32_t worstMs) const;
  waitingclients::Room alertRoom() const;
  void serviceAlertCheck(uint32_t now);
#if !defined(USP_MINI_POWER) || USP_MINI_POWER
  void serviceSvitlobot(SvitlobotSend what);
  void serviceHostWatch(uint32_t now);
#endif  // USP_MINI_POWER
  bool serviceLan(uint32_t now,bool alertGate);
  bool servicePower(uint32_t now);
  const char* powerBlockReason();
  bool fetchPower(PowerRuntime& p,bool summary,bool& tooLarge);
#if !defined(USP_MINI_POWER) || USP_MINI_POWER
  void serviceBackup(PowerRuntime& p,PowerRequest part);
#endif
  bool acceptPower(PowerRuntime& p,bool summary,const PowerSummary& streamed,
                   const char* body,size_t size);
  void finishAlert(int status,bool tooLarge);
  TrustRef alertRoots(AlertServer server) const;
  void noteAlertServer(int status,bool tooLarge);
  void alertServerChanged();
  void acceptKyivBackup();
  void acceptRegional(RegionalFrame& frame,const AlertMap* seen);
  void serviceRegionalAlert();
  void serviceKyivAlert();
  struct ForecastJob;
  bool fetchForecast(const ForecastJob& job,int& status);
  void serviceWeather();
  inline bool weather2Due(uint32_t now) const;
  void serviceWeather2();
  bool serviceLowPriority(uint32_t now);
  inline bool updateDue(uint32_t now) const;
  void serviceUpdate();
  void expireUpdateNotice(uint32_t now);
  void showUpdate(const char* version);
#if USP_MINI_TARGETS
  void forgetTargets();
  bool ownTargets() const;
  bool targetsDue(uint32_t now);
  void serviceTargets();
  void noteUnplaced(const RegionalTargets& found);
  bool ballisticDue(uint32_t now) const;
  void serviceBallistic();
#endif
  bool targetsRecent() const;   // the last good target list is recent
  bool targetsUsable() const;
  PowerRuntime* powerRuntime_=nullptr;
  bool powerEnabled_=false;
  bool powerAllocationTried_=false;
  uint32_t powerAllocationAt_=0,powerRevision_=0;
  const char* powerError_="disabled";
  AlertState alerts_;
  RegionalState regional_;
  RegionalDisplay ownDisplay() const;   // by the panel's own checks only
#if USP_MINI_ALERT_RELAY
  RelayVoice* relay_=nullptr;   // kept by MiniAlertRelay.cpp while it is on
#endif
  char alertDistrict_[kDistrictKeySize]={};       // see setAlertDistrict()
  char alertDistrictName_[kDistrictNameSize]={};
  Weather weather_;
  std::unique_ptr<SecondWeather> weather2_;   // nullptr: no second place
  bool weather2NoMemory_=false;               // the last try to take its memory failed
  uint32_t weather2NoMemoryAt_=0;             // millis() of that try
  uint32_t weather2Requests_=0;               // requests for it started since the start
  bool weather2Asked_=false;                  // a request for it was made since the start
  uint32_t weather2AskedAt_=0;                // millis() when the last one ended
  bool weatherSeen_ = false;
  float latitude_=91, longitude_=181;
  uint32_t locationId_=0;
  uint8_t forecastDays_=0;
  mutable bool weatherExpired_=false;
  bool alertTried_ = false, weatherTried_ = false;
  bool weatherEnabled_ = true;
  bool saving_ = false;            // energy saving, see setSaving()
  bool alertsEnabled_ = true;
  uint16_t alertRx_=4096, weatherRx_=4096;
  uint32_t networkDone_=0;
  bool networkTried_=false;
  uint8_t firstBackground_=1;  // first source bit to consider next time
  FetchDiag alertDiag_, weatherDiag_;
#if defined(ARDUINO_ARCH_ESP8266)
  WeatherAdmission weatherAdmission_;
  WeatherTrustPolicy weatherTrust_;
  AlertTrustPolicy alertTrust_[3];   // one per AlertServer
#endif
  uint32_t alertAt_ = 0, weatherAt_ = 0, weatherGood_ = 0;
  uint32_t alertDelay_ = 10000, weatherDelay_ = 900000;
  AlertRetry alertRetry_;          // how the last alert checks ended
  AlertSource source_;             // the server for the alert checks
  // The mark ("ETag") of the last list of siren.pp.ua that was accepted, ""
  // when the next check has to read the whole list.
  char sirenTag_[kListTagSize]={};
  char sirenOldest_[20]={};        // RegionalFrame::oldest of that list
  uint32_t sirenLists_=0;          // lists of siren.pp.ua read so far: their version
  uint8_t weatherErrors_ = 0;      // main weather requests in a row that failed
  uint32_t alertLateMaxMs_ = 0;    // the latest an alert check started (alertLateMs)
  uint32_t alertChecks_ = 0;       // alert checks started since boot
#if USP_MINI_DIAG_REPORTS
  uint32_t alertMemorySkips_ = 0;
  uint16_t diagRx_ = 4096;         // TLS receive buffer of the reports
  bool diagOtherRoots_ = false;    // the certificates to load (serviceDiag())
#endif
  AlertSuccess alertSuccess_;      // the last valid alert answer
  AlertSkip alertSkip_;            // the last check not sent for lack of memory
  SourceFails sourceFails_;        // failed requests of the other sources
  WeatherRevisions weatherRevisions_;
  const char* alertError_ = "not checked";
  const char* weatherError_ = "not checked";
  // Check for a newer firmware (MiniUpdateCheck.h).
  char updateVersion_[kUpdateVersionMax] = "";
  const char* updateError_ = "not checked";
  uint32_t updateAt_ = 0, updateDelay_ = kUpdateFirstMs, updateRevision_ = 0;
  uint32_t updateGood_ = 0;               // when a check last worked
  bool updateChecked_ = false;            // a check has worked since the start
  bool betaUpdates_ = false;              // read the test list of this board
  uint16_t updateRx_ = kUpdateRx;         // grows when GitHub's answer does not fit
#if USP_MINI_CURRENCY
  // Exchange rates (MiniCurrency.h).
  bool currencyEnabled_ = false, currencyTried_ = false, ratesKnown_ = false;
  CurrencySource currencySource_ = CurrencySource::Privat;
  CurrencyRates rates_;
  RatesAge ratesShownAge_ = RatesAge::Fresh;  // age class last told to the screen
  uint32_t ratesAt_ = 0;                  // millis() when the rates came
  uint32_t currencyAt_ = 0, currencyDelay_ = 0, currencyRevision_ = 0;
  uint16_t currencyRx_ = 4096;            // grows when a TLS record does not fit
  FetchDiag currencyDiag_;
  const char* currencyError_ = "disabled";
  DataFileTrustPolicy currencyTrust_;     // certificates for the rates file (ESP8266)
#endif
#if USP_MINI_CRYPTO
  bool cryptoEnabled_ = false;
  CryptoRates crypto_;
  uint32_t cryptoMask_=kAllCoins;
  RatesAge cryptoAge_ = RatesAge::Expired;
  uint32_t cryptoGoodAt_ = 0, cryptoAt_ = 0, cryptoDelay_ = 0, cryptoRevision_ = 0;
  uint16_t cryptoRx_ = 4096;
  FetchDiag cryptoDiag_;
  const char* cryptoError_ = "disabled";
#endif
  // Air quality of the weather place (MiniAir.h).
  Air air_;
  bool airEnabled_ = false, airTried_ = false, airKnown_ = false;
  bool airOld_ = false;   // the air values are old (expireAir())
#if defined(ARDUINO_ARCH_ESP8266)
  WeatherTrustPolicy airTrust_;           // the same choice of certificates as weather
#endif
  FetchDiag airDiag_;                     // details of the last request
  char airTime_[kAirTimeSize] = "";       // hour of the last answer
  uint16_t airRx_ = 4096;                 // grows when a TLS record does not fit
  uint32_t airAt_ = 0, airGood_ = 0, airDelay_ = 0;
  const char* airError_ = "disabled";
#if USP_MINI_FUEL
  // Fuel prices (MiniFuel.h): one set of rows, filled from two files.
  struct FuelFeed {                       // the requests of one file
    uint32_t at = 0, delay = 0;           // last request and the wait after it
    uint32_t made = 0;                    // time of its last good file; 0: none
    uint16_t rx = 4096;                   // grows when a TLS record does not fit
    int16_t status = 0;                   // HTTP code of the last request
    bool tried = false;
    DataFileTrustPolicy trust;            // certificates to load (ESP8266)
    const char* error = "disabled";
  };
  FuelPrices fuel_;
  FuelFeed fuelFeeds_[kFuelFileCount];    // in the order of uspmini::kFuelFiles
  uint8_t fuelList_ = 0;                  // the chosen rows; 0: switched off
  uint32_t fuelRevision_ = 0;
#endif
#if USP_MINI_SPORTS
  // Sports screen: the race calendar (MiniSports.h), the tables and the
  // matches (MiniSportsTables.h). Each takes memory only while a view that
  // shows it is chosen.
  struct SportsFeed {                     // the requests of one file
    uint32_t at = 0, delay = 0;           // last request and the wait after it
    uint16_t rx = 4096;                   // grows when a TLS record does not fit
    int16_t status = 0;                   // HTTP code of the last request
    bool tried = false;
    DataFileTrustPolicy trust;            // certificates to load (ESP8266)
    const char* error = "disabled";
    // Without a constructor of its own the compiler keeps a ready copy of
    // the values above in RAM, one for each place that sets them.
    SportsFeed() {}
  };
  std::unique_ptr<SportsSchedule> sports_;
  std::unique_ptr<F1Tables> f1Tables_;
  std::unique_ptr<FootballBoard> football_;
  SportsFeed sportsFeeds_[kSportsFileCount];   // in the order of SportsFile
  uint8_t sportsFiles_ = 0;               // files in use, one bit each
  uint8_t footballChoice_ = 0;            // uspmini::Football
  uint32_t sportsRevision_ = 0;
#if USP_SPORTS_CUSTOM
  uint32_t sportsTries_ = 0;              // requests made (device check)
#endif
#endif
#if USP_MINI_ALERT_MAP
  // Alert map (MiniAlertMap.h).
  AlertMapStore mapStore_;
  bool mapEnabled_ = false, mapTried_ = false;
  int16_t mapStatus_ = 0;                 // HTTP code of the map's own last request
  uint16_t mapRx_ = 4096;                 // grows when a TLS record does not fit
  uint32_t mapAt_ = 0, mapDelay_ = 0;
  const char* mapError_ = "disabled";
  // Kinds of targets on the map (AreaKinds).
  MapKindsStore kindsStore_;
  bool kindsEnabled_ = false, kindsTried_ = false;
  uint8_t kindsEnlarged_ = 0;             // the area whose targets get marks
  bool kindsRefused_ = false;             // the last request got "slow down"
  uint32_t kindsAt_ = 0;
  const char* kindsError_ = "disabled";
#endif
#if USP_MINI_TARGETS
  uint8_t targets_ = 0;                   // ThreatBits of the last good list
  RegionalTargets unplaced_;              // missiles without a region, see unplacedThreats()
  uint32_t unplacedSince_ = 0;            // the list that first showed one of them
  bool targetsTried_ = false, targetsKnown_ = false;
  uint32_t targetsAt_ = 0, targetsGood_ = 0, targetsDelay_ = 0;
  const char* targetsError_ = "not checked";
  BallisticWatch ballistic_;              // Kyiv: the report of alerts.in.ua
#endif
#if USP_MINI_NEAREST
  NearestTarget nearest_;                 // of the last good list, see nearestTarget()
#endif
#if USP_MINI_SHELLY
  char shellyHost_[16] = "";              // "" while switched off
  ShellyType shellyType_ = ShellyType::ThreePhase;
  uint8_t shellyPhase_ = 0, shellyFails_ = 0;
  ShellyStatus shelly_;
  uint32_t shellyAt_ = 0, shellyDelay_ = 0, shellyRevision_ = 0;
  const char* shellyError_ = "disabled";
#endif
#if !defined(USP_MINI_POWER) || USP_MINI_POWER
  /** Another device: what the old one measured no longer applies. */
  void forgetPowerDay() { meterHistory_.clear(); dayLoaded_=false; }
  uint32_t dayNumber() const;
  void recordPower(MeterSample sample);
  PowerHistory meterHistory_;
  uint32_t daySavedAt_=0;     // the next save counts from here (MiniPowerDayFile.h)
  bool dayLoaded_=false;      // the file was read, so it may be written
  bool compareHost_=false;
#endif
  uint32_t statusRevision_=0;
#if !defined(USP_MINI_POWER) || USP_MINI_POWER
  bool hostReply_=false, hostChecked_=false, hostStartError_=false;
  MainsWatch mains_;                      // mains seen by the Shelly or the ping (SvitloBot)
  MainsSince mainsSince_;                 // since when the mains is on or off
  char svitloHost_[16] = "";              // device to ping (Host mode)
  uint32_t hostAt_ = 0, hostDelay_ = 0;   // last ping check and the wait after it
  // Number of the SvitloBot setting (mode and device), raised on each
  // change, and the number a running ping check was started for: the
  // answer of a check for an older device is thrown away.
  uint8_t hostGen_ = 0, hostPingGen_ = 0;
  // SvitloBot reports (MiniSvitlobot.h).
  SvitlobotMode svitloMode_ = SvitlobotMode::Off;
  char svitloKey_[kSvitlobotKeySize] = "";
  uint32_t svitloOffMs_ = uint32_t(kSvitlobotOffDefaultSec)*1000;
  SvitlobotSender svitlo_;
  int svitloStatus_ = 0;                  // HTTP code of the last request
  const char* svitloError_ = "disabled";
#endif  // USP_MINI_POWER
};
extern MiniClient miniClient;
const char* alertName(Alert state);
}
