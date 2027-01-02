// Stand-in for src/MiniClient.cpp in the screen picture test
// (tests/test_screens.py). The real one downloads alerts, weather, rates
// and plans. This one takes them from `world` (fake_world.h) each time the
// screen code passes the settings to it (the set...() calls at the start of
// MiniMode::service()). The screens then read them through the real
// MiniClient.h. Never part of the firmware.
#include <Arduino.h>

#include <cstring>

#include "Clock.h"
#include "MiniFuelFeed.h"
#include "MiniFunctions.h"
#include "Net.h"
#include "fake_world.h"

// Of src/WebPortal.cpp: the texts of the status, which no screen writes.
template void smalltv::jsonout::text(StatusOut&, const char*);
template void smalltv::jsonout::reason(StatusOut&, const char*);

namespace uspmini {

MiniClient miniClient;

// ---- alerts -------------------------------------------------------------
bool MiniClient::lanStepFits(uint32_t) const { return !world.alertCheckSoon; }
void MiniClient::setAlertsEnabled(bool enabled) {
  alertsEnabled_ = enabled;
  alertRetry_.skips = world.alertSkips;
}
void MiniClient::setAlertRegion(uint16_t region) { regional_.select(region); }

void MiniClient::setAlertDistrict(const char* key, const char* name) {
  ++world.feedConfigurations;
  strlcpy(alertDistrict_, key ? key : "", sizeof(alertDistrict_));
  strlcpy(alertDistrictName_, name ? name : "", sizeof(alertDistrictName_));
}

RegionalDisplay MiniClient::regionalDisplay() const { return world.regional; }

// As in src/MiniClient.cpp: nothing while alerts are off; a region's state
// comes from its NEPTUN report, Kyiv's from Kyiv Digital.
Alert MiniClient::alert() const {
  if (!alertsEnabled_) return Alert::Clear;
  if (!regionalMode()) return world.alert;
  switch (world.regional) {
    case RegionalDisplay::Clear: return Alert::Clear;
    case RegionalDisplay::ReportedWarning:
    case RegionalDisplay::ReportedActive: return Alert::Active;
    case RegionalDisplay::StaleWarning:
    case RegionalDisplay::StaleActive: return Alert::StaleActive;
    default: return Alert::Unknown;
  }
}

// The kinds of targets: Kyiv names them in its alert, a region only while
// its red-level report is fresh (as in src/MiniClient.cpp).
uint8_t MiniClient::threats() const {
  if (!alertsEnabled_) return 0;
  if (!regionalMode()) return world.threats;
  return world.regional == RegionalDisplay::ReportedActive ? world.threats : 0;
}
uint8_t MiniClient::colourTargets() const { return world.threats; }
uint8_t MiniClient::unplacedThreats() const { return 0; }
const NearestTarget* MiniClient::nearestTarget() const {
  return world.nearest.kind ? &world.nearest : nullptr;
}

// ---- weather and air ----------------------------------------------------
void MiniClient::setWeatherLocation(float, float, uint32_t, uint8_t days) {
  forecastDays_ = days;
  weather_ = world.weather;
  weather_.forecastDays = days;   // the service sends the days asked for
  weatherSeen_ = world.weatherSeen;
  weatherGood_ = uint32_t(world.weatherAt);
  weatherError_ = world.weatherFails ? "HTTP transport" : weatherSeen_ ? "" : "not checked";
  weatherRevisions_ = WeatherRevisions(world.revision, world.weather2Revision);
}
bool MiniClient::weatherFresh() const { return weatherSeen_ && world.weatherFresh; }

void MiniClient::setWeather2(bool enabled, float lat, float lon, uint32_t id) {
  if (!enabled) {
    weather2_.reset();
    return;
  }
  if (!weather2_) weather2_.reset(new SecondWeather);
  weather2_->lat = lat;
  weather2_->lon = lon;
  weather2_->id = id;
  weather2_->data = world.weather2;
  weather2_->data.forecastDays = forecastDays_;
  weather2_->seen = true;   // the second place had a forecast before
}
bool MiniClient::weather2Fresh() const {
  return weather2_ && weather2_->seen && world.weather2Fresh;
}

void MiniClient::setAir(bool enabled) {
  airKnown_ = enabled && world.airKnown;
  airOld_ = world.airOld;
  air_ = world.air;
}

// ---- rates and fuel -----------------------------------------------------
void MiniClient::setCurrency(bool enabled, uint8_t source) {
  currencySource_ = CurrencySource(source);
  ratesKnown_ = enabled && world.ratesKnown;
  rates_ = world.rates;
  ratesShownAge_ = world.ratesAge;
  ratesAt_ = uint32_t(world.ratesAt);
  currencyRevision_ = world.revision;
}

// The prices are of the coins asked for (`mask`).
void MiniClient::setCrypto(bool enabled, uint32_t mask) {
  crypto_ = world.crypto;
  crypto_.mask = mask;
  cryptoAge_ = enabled ? world.cryptoAge : RatesAge::Expired;
  cryptoGoodAt_ = uint32_t(world.cryptoAt);
  cryptoRevision_ = world.revision;
}

// In place of src/MiniFuelFeed.cpp: the prices of `world` for the chosen
// rows `list` (0: the screen is off). Without prices the time stays 0, so
// prices() gives nothing, as in the real one. Nothing is ever asked.
FuelFeed fuelFeed;
void FuelFeed::choose(MiniClient&, uint8_t list) {
  list_ = list;
  prices_ = list && world.fuelKnown ? world.fuel : FuelPrices{};
  revision_ = world.revision;
}
int FuelFeed::shownFile() const { return 0; }
int FuelFeed::due(uint32_t) const { return -1; }
void FuelFeed::ask(MiniClient&, int) {}

// The sports files of `world` that the chosen `views` need.
void MiniClient::setSports(uint8_t views, uint8_t) {
  sportsFiles_ = sportsFiles(views);
  sports_.reset(sportsFiles_ & 1 && world.sportsKnown ? new SportsSchedule(world.sports) : nullptr);
  f1Tables_.reset(sportsFiles_ & 2 && world.sportsKnown ? new F1Tables(world.f1) : nullptr);
  football_.reset(sportsFiles_ & 4 && world.sportsKnown ? new FootballBoard(world.football) : nullptr);
  sportsRevision_ = world.revision;
}

// The levels of all regions of `world`, while the map screen is on.
void MiniClient::setAlertMap(bool enabled) {
  if (enabled != mapEnabled_) mapStore_.clear();
  mapEnabled_ = enabled;
  if (enabled && world.mapKnown) noteAlertMap(world.map, 0);
}
// The kinds of threats of `world`, while the signs are on.
void MiniClient::setMapKinds(bool enabled, uint8_t) {
  if (enabled != kindsEnabled_) kindsStore_.clear();
  kindsEnabled_ = enabled;
  if (enabled && world.kindsKnown) kindsStore_.accept(world.kinds, uint32_t(world.kindsAt));
}
void MiniClient::noteAlertMap(const AlertMap& seen, uint32_t) {
  static uint32_t lists = 0;   // every list is a new one: they never conflict
  mapStore_.accept(seen, ++lists, uint32_t(world.mapAt));
}

// ---- power: plan, Shelly and SvitloBot ----------------------------------
void MiniClient::setPower(bool enabled, const char*, const char*) {
  powerEnabled_ = enabled;
  powerRevision_ = world.revision;
}
const PowerSnapshot* MiniClient::power() const { return powerEnabled_ ? &world.power : nullptr; }

// As in src/MiniClient.cpp: the real check of the plan's age and dates.
PowerViewState MiniClient::powerState() const {
  if (!powerEnabled_ || !clockTrusted()) return PowerViewState::Unknown;
  return powerView(world.power, int64_t(world.now), netConnected());
}

// A reading comes every 15 seconds: the last one is 12 seconds old.
void MiniClient::setShelly(bool enabled, const char* host, uint8_t type, uint8_t phase) {
  strlcpy(shellyHost_, enabled && host ? host : "", sizeof(shellyHost_));
  shellyType_ = ShellyType(type);
  shellyPhase_ = phase;
  shelly_ = world.shelly;
  shelly_.goodAt = uint32_t(millis() - 12000);
  shellyFails_ = world.shellyFails;
  shellyError_ = world.shellyFails ? "no answer" : "";
  shellyRevision_ = world.revision;
}

// Off without an address; waiting before the first reading; else fresh
// while Wi-Fi works and the readings come.
ShellyView MiniClient::shellyView() const {
  if (!shellyHost_[0]) return ShellyView::Off;
  if (!shelly_.count) return ShellyView::Unknown;
  return world.wifi && !world.shellyFails ? ShellyView::Reported : ShellyView::Stale;
}

// The mains state lasts world.mainsMinutes. Without world.mainsSeen it is
// known since the start (so its length is "or earlier"); with it the panel
// saw the change from the other state. The last report ("no power" during
// an outage) went out at world.svitlobotSentAt, and the source was checked
// at world.sourceCheckedAt unless world.sourceChecked is false.
void MiniClient::setSvitlobot(uint8_t mode, const char* key, uint16_t offSec, const char*) {
  svitloMode_ = validSvitlobotKey(key) ? SvitlobotMode(mode) : SvitlobotMode::Off;
  svitloOffMs_ = uint32_t(offSec) * 1000;
  mainsSince_ = MainsSince{};
  const uint32_t now = uint32_t(millis());
  const Mains mains = svitlobotMains();
  // The length is fed in steps of at most 1000 hours, which millis() can
  // hold, so a case may ask for any length up to the largest number.
  uint32_t at = 0;
  if (world.mainsSeen) mainsSince_.update(mains == Mains::On ? Mains::Off : Mains::On, at);
  mainsSince_.update(mains, at);
  for (uint32_t left = world.mainsMinutes; left;) {
    const uint32_t step = left < 60000 ? left : 60000;
    at += step * 60000;
    mainsSince_.update(mains, at);
    left -= step;
  }
  mains_ = MainsWatch{};
  if (world.sourceChecked) mains_.note(mains != Mains::Off, uint32_t(world.sourceCheckedAt));
  svitlo_ = SvitlobotSender{};
  svitlo_.sent(mains == Mains::Off ? SvitlobotSend::PingOff : SvitlobotSend::Ping,
               world.svitlobotStatus == 200, uint32_t(world.svitlobotSentAt),
               world.svitlobotStatus);
  svitloStatus_ = world.svitlobotStatus;
  statusRevision_ = world.revision;
}
Mains MiniClient::svitlobotMains() const {
  return svitloMode_ == SvitlobotMode::Off ? Mains::Unknown : world.mains;
}

// ---- the rest -----------------------------------------------------------
// A newer firmware is "found" here: the fake has no update check.
void MiniClient::setBetaUpdates(bool) {
  strlcpy(updateVersion_, world.updateVersion.c_str(), sizeof(updateVersion_));
  updateRevision_ = world.revision;
}
void MiniClient::service() {
  ++world.serviceCalls;
  // The last good alert check was 3 seconds ago, while the checks work.
  alertError_ = world.alertFailsFrom ? "HTTP transport" : world.alertSeen ? "" : "not checked";
  if (world.alertSeen)
    alertSuccess_.note(uint32_t(world.alertFailsFrom ? world.alertFailsFrom : millis() - 3000));
  // The meter keeps reporting even when settings have not changed.
  const uint32_t reading = uint32_t(millis() - 12000);
  if (shellyHost_[0] && shelly_.goodAt != reading) {
    shelly_.goodAt = reading;
    ++shellyRevision_;
  }
  // New levels of the regions come with the network work.
  if (mapEnabled_ && world.mapKnown) noteAlertMap(world.map, 0);
  // The same for the targets; a list that is too old goes as in the firmware.
  if (!world.kindsKnown) kindsStore_.clear();
  else if (kindsEnabled_) kindsStore_.accept(world.kinds, uint32_t(world.kindsAt));
  kindsStore_.tick(millis());
}

}  // namespace uspmini
