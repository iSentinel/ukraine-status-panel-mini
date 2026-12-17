#include "Settings.h"
#include "MiniCryptoRates.h"
#include "MiniApPolicy.h"
#include "MiniSettingsIntegrity.h"
#include "MiniFactoryReset.h"
#include "MiniWifiSettingsApply.h"
#include "MiniCities.h"
#include "MiniScreenOrder.h"
#include "MiniRegionalEvidence.h"
#include "MiniPowerIds.h"
#include "MiniPowerLayout.h"
#include "MiniShelly.h"
#include "MiniSvitlobot.h"
#include "AtomicJson.h"
#include "MiniJsonText.h"
#include "MiniZoneClockJson.h"
#include "Platform.h"   // platformChipId(): recognise the old default network name
#include <LittleFS.h>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_partition.h>   // the "spiffs" partition that holds LittleFS
#else
#include <flash_hal.h>  // FS_PHYS_ADDR / FS_PHYS_BLOCK: where LittleFS lives in flash
#endif
#include <string.h>
#include <ctype.h>
#include <stdlib.h>

// Text checks of the settings JSON (MiniJsonText.h).
using uspmini::copyText;
using uspmini::fitsChecked;
using uspmini::validUtf8Text;

static const char* CONFIG_PATH = "/config.json";

// ===========================================================================
// Clock / night mode slice
// ===========================================================================
static uint16_t hhmmToMin(const char* s, uint16_t fallback) {
  if (!s || !s[0]) return fallback;
  int h = 0, m = 0;
  if (sscanf(s, "%d:%d", &h, &m) != 2) return fallback;
  if (h < 0 || h > 23 || m < 0 || m > 59) return fallback;
  return (uint16_t)(h * 60 + m);
}
// Write exactly HH:MM using a local mutable buffer. ArduinoJson 7.4.3
// copies mutable RAM strings into the document.
static void minToHhmm(uint16_t v,char (&out)[6]) {
  if(v>1439)v=0;
  const unsigned h=v/60,m=v%60;
  out[0]='0'+h/10;out[1]='0'+h%10;out[2]=':';
  out[3]='0'+m/10;out[4]='0'+m%10;out[5]=0;
}
// A colour for JSON: "#rrggbb", or "" for "no own colour". Returns `out`
// as a mutable string, so ArduinoJson copies it (the buffer is reused).
static char* colorText(uint32_t color,char (&out)[12]) {
  out[0]=0;   // 12 bytes: room enough that the compiler sees no cut
  if(color!=uspmini::kNoOwnColor)snprintf(out,sizeof(out),"#%06x",unsigned(color&0xFFFFFF));
  return out;
}
// JSON names of the clock screen parts, in uspmini::ClockRole order.
static const char* const kClockRoleKeys[uspmini::kClockRoleCount]={
    "digits","colon","seconds","date","city","second"};

bool ClockSettings::validPowerLocation(JsonObjectConst loc) {
  if(loc.isNull()||!loc["operator"].is<const char*>()||!loc["group"].is<const char*>())return false;
  auto op=loc["operator"].as<JsonString>(), group=loc["group"].as<JsonString>();
  if(!op.c_str()||!group.c_str()||strlen(op.c_str())!=op.size()||strlen(group.c_str())!=group.size())return false;
  return (op.size()==0&&group.size()==0)||
      (uspmini::safeId(op.c_str(),false)&&uspmini::safeId(group.c_str(),true));
}
// A new panel: weather for the first city of the list, the usual screens,
// no outage group, no Shelly, no SvitloBot, no second clock.
static void defaultSources(ClockSettings& c) {
  c.weatherCity   = 0;
  c.weatherId = 0;
  c.weatherName[0] = 0;
  c.weather2Lat = c.weather2Lon = 0;
  c.weather2Id = 0;
  c.miniWeatherLayout = 0;
  c.weather2Name[0] = 0;     // no second weather place
  c.miniScreens   = uspmini::kDefaultScreens;
  c.miniScreenOrder = uspmini::kDefaultScreenOrder;
  c.miniPowerOperator[0]=c.miniPowerGroup[0]=0;
  c.miniShellyHost[0]=0;
  c.miniShellyType=c.miniShellyPhase=0;
#if USP_MINI_POWER
  c.miniSvitlobotMode=uint8_t(uspmini::SvitlobotMode::Off);
  c.miniSvitlobotKey[0]=0;
  c.miniSvitlobotOffSec=uspmini::kSvitlobotOffDefaultSec;
  c.miniSvitlobotHost[0]=0;
#endif  // USP_MINI_POWER
  c.clock2Tz[0]=c.clock2Posix[0]=c.clock2Label[0]=0;
#if USP_MINI_WORLD_CLOCK
  for(auto& w:c.worldClocks)w.tz[0]=w.posix[0]=w.label[0]=0;   // no world clocks
#endif
  c.miniDistrictKey[0]=c.miniDistrictName[0]=0;
}
// A new panel: alerts for Kyiv on the priority screen and the usual look.
static void defaultLooks(ClockSettings& c) {
  c.miniRotateSec = 15;
  c.miniAlertPriority = true;
  c.miniAlertInRotation = false;
  c.miniAlertsOn = true;
  c.miniOffAbroad = 0;
  c.miniAlertRegion = 31;
  c.miniTimeFormat = 2;
  c.miniDateFormat = 2;
  c.miniAlertDuration = true;
  c.miniAlertFrame = false;
  c.miniBackground = kDefaultBackground;
  c.miniSecondsPosition = 0;   // as before 0.5.3
  for (uint32_t& color : c.miniClockColors) color = uspmini::kNoOwnColor;
  c.miniCurrencySource = uint8_t(uspmini::CurrencySource::Privat);
  c.miniCurrencyList = uspmini::kCurrencyDefault;
  c.miniCoinList = uspmini::kAllCoins;
  c.miniFuelList = uspmini::kFuelDefault;
  c.miniForecastDays = 0;
  c.miniAirOn = false;     // one more request an hour: the owner switches it on
  c.miniWeatherLines = uspmini::kWeatherAllLines;
  c.miniPowerLayout = 0;   // the original two-band screen
  c.miniPowerLargeCells = false;   // the grid as it was before 0.5.1
  c.miniPowerShowProgress = false;  // large cells: no progress bar,
  c.miniPowerShowNote = false;      // and no note (as in 0.5.1)
}
// A new panel: night schedule, curfew note off, sun schedule off.
static void defaultLight(ClockSettings& c) {
  c.nightEnabled  = DEFAULT_NIGHT_ENABLED;
  c.nightStartMin = DEFAULT_NIGHT_START_MIN;
  c.nightEndMin   = DEFAULT_NIGHT_END_MIN;
  c.nightLevel    = DEFAULT_NIGHT_LEVEL;
  c.miniCurfewOn = false;          // the owner types the local hours first
  c.miniCurfewStartMin = 0;        // 00:00
  c.miniCurfewEndMin = 5 * 60;     // 05:00
  c.lat = c.lon     = 0;
  c.lat=uspmini::city(c.weatherCity).lat;
  c.lon=uspmini::city(c.weatherCity).lon;
  c.sunEnabled    = false;
  c.sunLow        = 5;
  c.sunRise = c.sunSet = 60;
  c.sunOverlap    = 0;
}
bool ClockSettings::setDefaults() {
  const bool tzOk=uspmini::checkedText(tz,DEFAULT_TZ_NAME,strlen(DEFAULT_TZ_NAME));
  const bool posixOk=uspmini::checkedText(tzPosix,DEFAULT_TZ_POSIX,strlen(DEFAULT_TZ_POSIX));
  const bool langOk=uspmini::checkedText(lang,"uk",2);
  defaultSources(*this);
  defaultLooks(*this);
  defaultLight(*this);
  miniBetaUpdates = false;   // update check: releases only
  return tzOk&&posixOk&&langOk;
}

// Time zone, language, weather place and which screens are shown.
static void placeToJson(const ClockSettings& c, JsonObject o) {
  o["tz"]           = c.tz;
  o["tzPosix"]      = c.tzPosix;
  o["lang"]         = c.lang;
  if (uspmini::validCity(c.weatherCity)) {
    o["weatherCity"] = c.weatherCity;
  } else {
    auto place = o["weatherLocation"].to<JsonObject>();
    place["id"] = c.weatherId;
    place["label"] = c.weatherName;
    place["lat"] = c.lat;
    place["lon"] = c.lon;
  }
  if (c.weather2Name[0]) {
    auto place = o["weather2Location"].to<JsonObject>();
    place["id"] = c.weather2Id;
    place["label"] = c.weather2Name;
    place["lat"] = c.weather2Lat;
    place["lon"] = c.weather2Lon;
  } else {
    o["weather2Location"] = nullptr;
  }
  o["miniWeatherLayout"] = c.miniWeatherLayout;
  o["miniScreens"]  = c.miniScreens;
  uspmini::writeScreenOrder(o["miniScreenOrder"].to<JsonArray>(),c.miniScreenOrder);
}
// Rotation, alerts and the look of the clock screen.
static void alertsToJson(const ClockSettings& c, JsonObject o) {
  o["miniRotateSec"] = c.miniRotateSec;
  o["miniAlertPriority"] = c.miniAlertPriority;
  o["miniAlertInRotation"] = c.miniAlertInRotation;
  o["miniAlerts"] = c.miniAlertsOn;
  o["miniOffAbroad"] = c.miniOffAbroad;
  o["miniAlertRegion"] = c.miniAlertRegion;
  auto district=o["miniDistrict"].to<JsonObject>();
  district["key"]=c.miniDistrictKey;
  district["name"]=c.miniDistrictName;
  o["miniTimeFormat"] = c.miniTimeFormat;
  o["miniDateFormat"] = c.miniDateFormat;
  o["miniAlertDuration"] = c.miniAlertDuration;
  o["miniAlertFrame"] = c.miniAlertFrame;
}
// Colours, currency, forecast and the look of the Power screen.
static void lookToJson(const ClockSettings& c, JsonObject o) {
  char color[12];
  o["miniBackground"] = colorText(c.miniBackground, color);
  o["miniSecondsPosition"] = c.miniSecondsPosition;
  auto colors = o["miniClockColors"].to<JsonObject>();
  for (int i = 0; i < uspmini::kClockRoleCount; i++)
    colors[kClockRoleKeys[i]] = colorText(c.miniClockColors[i], color);
  auto currency = o["miniCurrency"].to<JsonObject>();
  currency["source"] = c.miniCurrencySource;
  currency["list"] = c.miniCurrencyList;
  currency["crypto"] = c.miniCoinList;
  o["miniFuel"] = c.miniFuelList;
  o["miniForecastDays"] = c.miniForecastDays;
  o["miniAirOn"] = c.miniAirOn;
  o["miniWeatherLines"] = c.miniWeatherLines;
  o["miniPowerLayout"] = c.miniPowerLayout;
  o["miniPowerLargeCells"] = c.miniPowerLargeCells;
  o["miniPowerShowProgress"] = c.miniPowerShowProgress;
  o["miniPowerShowNote"] = c.miniPowerShowNote;
}
// Outage group, Shelly, SvitloBot (its key only with `includeSecrets`)
// and the second clock.
static void devicesToJson(const ClockSettings& c, JsonObject o, bool includeSecrets) {
  auto power=o["miniPower"].to<JsonObject>();
  power["operator"]=c.miniPowerOperator;
  power["group"]=c.miniPowerGroup;
  auto shelly=o["miniShelly"].to<JsonObject>();
  shelly["host"]=c.miniShellyHost;
  shelly["type"]=c.miniShellyType;
  shelly["phase"]=c.miniShellyPhase;
#if USP_MINI_POWER
  auto svitlo=o["miniSvitlobot"].to<JsonObject>();
  svitlo["mode"]=c.miniSvitlobotMode;
  svitlo["keySet"]=c.miniSvitlobotKey[0]!=0;
  if(includeSecrets)svitlo["key"]=c.miniSvitlobotKey;
  svitlo["offSec"]=c.miniSvitlobotOffSec;
  svitlo["host"]=c.miniSvitlobotHost;
#endif  // USP_MINI_POWER
  auto second=o["clock2"].to<JsonObject>();
  second["tz"]=c.clock2Tz;
  second["tzPosix"]=c.clock2Posix;
  second["label"]=c.clock2Label;
#if USP_MINI_WORLD_CLOCK
  auto world=o["worldClocks"].to<JsonArray>();   // only the clocks in use
  for(const auto& w:c.worldClocks) {
    if(!w.posix[0])continue;
    auto one=world.add<JsonObject>();
    one["tz"]=w.tz;
    one["tzPosix"]=w.posix;
    one["label"]=w.label;
  }
#endif
}
// Night schedule, curfew hours, coordinates and the sun schedule.
static void lightToJson(const ClockSettings& c, JsonObject o) {
  o["nightEnabled"] = c.nightEnabled;
  char hhmm[6];
  minToHhmm(c.nightStartMin,hhmm);o["nightStart"]=hhmm;
  minToHhmm(c.nightEndMin,hhmm);o["nightEnd"]=hhmm;
  o["nightLevel"]   = c.nightLevel;
  o["miniCurfewOn"] = c.miniCurfewOn;
  minToHhmm(c.miniCurfewStartMin,hhmm);o["miniCurfewStart"]=hhmm;
  minToHhmm(c.miniCurfewEndMin,hhmm);o["miniCurfewEnd"]=hhmm;
  o["lat"]          = c.lat;
  o["lon"]          = c.lon;
  o["sunEnabled"]   = c.sunEnabled;
  o["sunLow"]       = c.sunLow;
  o["sunRise"]      = c.sunRise;
  o["sunSet"]       = c.sunSet;
  o["sunOverlap"]   = c.sunOverlap;
}

// Writes the settings as JSON for the config file, the export and the web
// page. The keys keep the order they always had.
void ClockSettings::toJson(JsonObject o, bool includeSecrets) const {
  placeToJson(*this, o);
  alertsToJson(*this, o);
  lookToJson(*this, o);
  devicesToJson(*this, o, includeSecrets);
  lightToJson(*this, o);
  o["miniBetaUpdates"] = miniBetaUpdates;   // update check: test versions too
}

// A colour from JSON: "" means "no own colour" (the usual one), "#rrggbb"
// a colour. Anything else (or no value) keeps `out` as it is.
static void colorFromJson(JsonVariantConst v, uint32_t& out) {
  if (!v.is<const char*>()) return;
  const char* text = v.as<const char*>();
  if (!text[0]) { out = uspmini::kNoOwnColor; return; }
  if (text[0] != '#' || strlen(text) != 7) return;
  for (int i = 1; i < 7; i++) if (!isxdigit((unsigned char)text[i])) return;
  out = strtoul(text + 1, nullptr, 16);
}

// True for a valid "miniCurrency" object: source 0..2 and list 1..7.
bool ClockSettings::validCurrency(JsonVariantConst v) {
  return uspmini::validCurrencySource(v["source"] | -1) &&
         uspmini::validCurrencyList(v["list"] | -1) &&
         uspmini::validCoinList(v["crypto"]);
}
// The currency screen choices: all supplied values must be valid, otherwise none
// is taken (false). No object at all keeps the settings and is fine (true).
bool ClockSettings::currencyFromJson(JsonVariantConst v) {
  if (v.isNull()) return true;
  if (!validCurrency(v)) return false;
  miniCurrencySource = uint8_t(v["source"].as<int>());
  miniCurrencyList = uint8_t(v["list"].as<int>());
  miniCoinList = v["crypto"] | uint32_t(uspmini::kAllCoins);
  return true;
}

// Read the "clock2" object (see uspmini::validZone()). An empty "tzPosix"
// turns the second clock off. A bad object is ignored as a whole, so the
// screen never shows half of an old and half of a new city.
bool ClockSettings::validClock2(JsonObjectConst o) const {
  return uspmini::validZone(clock2Tz, clock2Posix, clock2Label, o);
}
bool ClockSettings::clock2FromJson(JsonObjectConst o) {
  if (!validClock2(o)) return false;
  uspmini::copyZone(clock2Tz, clock2Posix, clock2Label, o);
  return true;
}

#if USP_MINI_WORLD_CLOCK
// The "worldClocks" list (see MiniZoneClockJson.h): checked as a whole,
// a bad list changes nothing.
bool ClockSettings::validWorldClocks(JsonVariantConst v) const {
  return uspmini::validWorldClockList(v);
}
bool ClockSettings::worldClocksFromJson(JsonVariantConst v) {
  return uspmini::readWorldClockList(v, worldClocks);
}
#endif

// Read the "miniDistrict" object: {"key": NEPTUN key, "name": screen name}.
// Both empty = the whole region. Checked as a whole: a bad object changes
// nothing.
bool ClockSettings::validDistrict(JsonObjectConst o) const {
  return !o.isNull() && fitsChecked(miniDistrictKey, o["key"], validUtf8Text) &&
         fitsChecked(miniDistrictName, o["name"], validUtf8Text);
}
bool ClockSettings::districtFromJson(JsonObjectConst o) {
  if (!validDistrict(o)) return false;
  copyText(miniDistrictKey, o["key"]);
  copyText(miniDistrictName, o["name"]);
  return true;
}

// Shelly meter: an IPv4 address (or "" for off), a known model and a phase.
// Checked as a whole, so a bad object changes nothing.
bool ClockSettings::validShelly(JsonObjectConst o) {
  if (o.isNull() || !o["host"].is<const char*>() || !o["type"].is<int>() ||
      !o["phase"].is<int>()) return false;
  const char* host = o["host"];
  const int type = o["type"], phase = o["phase"];
  return (!host[0] || uspmini::validShellyHost(host)) && type >= 0 &&
         type < uspmini::kShellyTypeCount && phase >= 0 && phase <= 2;
}
bool ClockSettings::shellyFromJson(JsonObjectConst o) {
  if (!validShelly(o)) return false;
  strlcpy(miniShellyHost, o["host"].as<const char*>(), sizeof(miniShellyHost));
  miniShellyType = uint8_t(o["type"].as<int>());
  miniShellyPhase = uint8_t(o["phase"].as<int>());
  return true;
}

#if USP_MINI_POWER
// SvitloBot: {"mode": 0..3, "offSec": 60..300, "key": "...", "host": IPv4
// address or ""}. A missing "host" keeps the stored one. Checked as a
// whole, so a bad object changes nothing. A missing or empty "key" keeps the
// stored one (the web page never receives it, so it sends none back);
// "removeKey": true deletes it.
bool ClockSettings::validSvitlobot(JsonObjectConst o) {
  if (o.isNull() || !o["mode"].is<int>() || !o["offSec"].is<int>()) return false;
  if (!uspmini::validSvitlobotMode(o["mode"].as<int>()) ||
      !uspmini::validSvitlobotOffSec(o["offSec"].as<int>())) return false;
  const char* key = o["key"] | "";
  const char* host = o["host"] | "";
  return (!key[0] || uspmini::validSvitlobotKey(key)) &&
         (!host[0] || uspmini::validShellyHost(host));   // any IPv4 address
}
bool ClockSettings::svitlobotFromJson(JsonObjectConst o) {
  if (!validSvitlobot(o)) return false;
  const char* key = o["key"] | "";
  if (o["host"].is<const char*>())
    strlcpy(miniSvitlobotHost, o["host"].as<const char*>(), sizeof(miniSvitlobotHost));
  miniSvitlobotMode = uint8_t(o["mode"].as<int>());
  miniSvitlobotOffSec = uint16_t(o["offSec"].as<int>());
  if (key[0]) strlcpy(miniSvitlobotKey, key, sizeof(miniSvitlobotKey));
  else if (o["removeKey"] | false) miniSvitlobotKey[0] = 0;
  return true;
}

#endif  // USP_MINI_POWER
bool ClockSettings::validWeatherLocation(JsonObjectConst loc) {
  auto label = loc["label"].as<JsonString>();
  if (!label || !label.size() || label.size() >= sizeof(weatherName) ||
      !loc["id"].is<uint32_t>() || !loc["lat"].is<double>() ||
      !loc["lon"].is<double>()) return false;
  const double lat = loc["lat"], lon = loc["lon"];
  if (!(lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180)) return false;
  return validUtf8Text(label.c_str(), label.size());
}

// The second weather place: null (no place) or the same object as the
// main place. A missing key is checked by the caller (it keeps the place).
bool ClockSettings::validWeather2Location(JsonVariantConst loc) {
  return loc.isNull() || validWeatherLocation(loc.as<JsonObjectConst>());
}

// Small readers for ClockSettings::fromJson(): a value of the wrong type or
// out of range keeps the old setting.
static void readBool(JsonVariantConst v, bool& out) {
  if (v.is<bool>()) out = v.as<bool>();
}
// A whole number accepted by `valid` (a function or lambda taking int).
template <class T, class Valid>
static void readValid(JsonVariantConst v, T& out, Valid valid) {
  if (v.is<int>() && valid(v.as<int>())) out = T(v.as<int>());
}
// A whole number from `lo` to `hi`.
template <class T>
static void readRange(JsonVariantConst v, T& out, int lo, int hi) {
  readValid(v, out, [lo, hi](int x) { return x >= lo && x <= hi; });
}
// A whole number, pulled into `lo`..`hi` when it is outside.
template <class T>
static void readClamped(JsonVariantConst v, T& out, int lo, int hi) {
  if (v.is<int>()) out = T(constrain(v.as<int>(), lo, hi));
}

// Time zone and screen language. False when a value has the wrong type.
bool ClockSettings::textFromJson(JsonObjectConst o) {
  if(!uspmini::optionalText(o["tz"])||!uspmini::optionalText(o["tzPosix"])||
     !uspmini::optionalText(o["lang"]))return false;
  if(!o["tz"].isUnbound()&&!uspmini::jsonText(tz,o["tz"]))return false;
  if(!o["tzPosix"].isUnbound()&&!uspmini::jsonText(tzPosix,o["tzPosix"]))return false;
  if(o["lang"].isUnbound())return true;
  const auto v=o["lang"].as<JsonString>();
  if(!v.c_str()||strlen(v.c_str())!=v.size())return false;
  const bool known=!strcmp(v.c_str(),"uk")||!strcmp(v.c_str(),"en")||!strcmp(v.c_str(),"ru");
  return !known||uspmini::checkedText(lang,v.c_str(),v.size());
}

// Night mode, clock look, colours and which screens rotate.
void ClockSettings::screensFromJson(JsonObjectConst o) {
  readBool(o["nightEnabled"], nightEnabled);
  if (o["nightStart"].is<const char*>()) nightStartMin = hhmmToMin(o["nightStart"], nightStartMin);
  if (o["nightEnd"].is<const char*>())   nightEndMin = hhmmToMin(o["nightEnd"], nightEndMin);
  readClamped(o["nightLevel"], nightLevel, 0, 100);
  readBool(o["miniCurfewOn"], miniCurfewOn);
  if (o["miniCurfewStart"].is<const char*>())
    miniCurfewStartMin = hhmmToMin(o["miniCurfewStart"], miniCurfewStartMin);
  if (o["miniCurfewEnd"].is<const char*>())
    miniCurfewEndMin = hhmmToMin(o["miniCurfewEnd"], miniCurfewEndMin);
  readRange(o["miniTimeFormat"], miniTimeFormat, 0, 2);
  readRange(o["miniDateFormat"], miniDateFormat, 0, 2);
  colorFromJson(o["miniBackground"], miniBackground);
  readValid(o["miniSecondsPosition"], miniSecondsPosition, uspmini::validSecondsPosition);
  // Each part on its own: a missing or wrong value keeps that part's colour.
  JsonObjectConst colors=o["miniClockColors"];
  for(int i=0;i<uspmini::kClockRoleCount;i++)
    colorFromJson(colors[kClockRoleKeys[i]],miniClockColors[i]);
  currencyFromJson(o["miniCurrency"]);
  readValid(o["miniFuel"], miniFuelList, uspmini::validFuelList);
  readValid(o["miniForecastDays"], miniForecastDays, uspmini::validForecastDays);
  readBool(o["miniAirOn"], miniAirOn);
  readValid(o["miniWeatherLines"], miniWeatherLines, uspmini::validWeatherLines);
  // Screens shown in rotation (bits of uspmini::Page). Unknown bits are
  // dropped; with none left the clock stays on.
  if (o["miniScreens"].is<int>()) {
    const int mask=o["miniScreens"].as<int>();
    if (mask>=0 && mask<=0xFFFF) miniScreens=uspmini::visibleScreens(uint16_t(mask));
  }
  if(!o["miniScreenOrder"].isUnbound())
    uspmini::readScreenOrder(o["miniScreenOrder"],miniScreenOrder);
  readRange(o["miniRotateSec"], miniRotateSec, 5, 300);
  if(!o["clock2"].isUnbound())clock2FromJson(o["clock2"].as<JsonObjectConst>());
#if USP_MINI_WORLD_CLOCK
  if(!o["worldClocks"].isUnbound())worldClocksFromJson(o["worldClocks"]);
#endif
}

// Alert display and the alert region and district.
void ClockSettings::alertFromJson(JsonObjectConst o) {
  readBool(o["miniAlertPriority"], miniAlertPriority);
  readBool(o["miniAlertInRotation"], miniAlertInRotation);
  readBool(o["miniAlerts"], miniAlertsOn);
  readRange(o["miniOffAbroad"], miniOffAbroad, 0, 3);
  readBool(o["miniAlertDuration"], miniAlertDuration);
  readBool(o["miniAlertFrame"], miniAlertFrame);
  if (o["miniAlertRegion"].is<int>()) {
    const int id=o["miniAlertRegion"].as<int>();
    if(id>=0 && id<=65535 && uspmini::validRegion(uint16_t(id)) && id!=miniAlertRegion) {
      miniAlertRegion=uint16_t(id);
      // A district belongs to one region: a new region without a new
      // district means the whole region.
      if(o["miniDistrict"].isUnbound()) miniDistrictKey[0]=miniDistrictName[0]=0;
    }
  }
  if(!o["miniDistrict"].isUnbound())districtFromJson(o["miniDistrict"].as<JsonObjectConst>());
}

// Power screen look, the schedule group, the Shelly meter and SvitloBot.
void ClockSettings::powerFromJson(JsonObjectConst o) {
  readValid(o["miniPowerLayout"], miniPowerLayout, uspmini::validPowerLayout);
  readBool(o["miniPowerLargeCells"], miniPowerLargeCells);
  readBool(o["miniPowerShowProgress"], miniPowerShowProgress);
  readBool(o["miniPowerShowNote"], miniPowerShowNote);
  if(!o["miniPower"].isUnbound()) {
    auto loc=o["miniPower"].as<JsonObjectConst>();
    if(validPowerLocation(loc)) {
      const char* op=loc["operator"];const char* group=loc["group"];
      memcpy(miniPowerOperator,op,strlen(op)+1);
      memcpy(miniPowerGroup,group,strlen(group)+1);
    }
  }
  if(!o["miniShelly"].isUnbound())shellyFromJson(o["miniShelly"].as<JsonObjectConst>());
#if USP_MINI_POWER
  if(!o["miniSvitlobot"].isUnbound())svitlobotFromJson(o["miniSvitlobot"].as<JsonObjectConst>());
#endif
}

// Weather place (a preset city or a searched place) and sun brightness.
void ClockSettings::weatherFromJson(JsonObjectConst o) {
  if (!o["weatherLocation"].isUnbound()) {
    auto loc = o["weatherLocation"].as<JsonObjectConst>();
    if (validWeatherLocation(loc)) {
      weatherCity = 255;
      weatherId = loc["id"];
      auto label = loc["label"].as<JsonString>();
      memcpy(weatherName, label.c_str(), label.size()+1);
      lat = loc["lat"];
      lon = loc["lon"];
    }
  } else if (o["weatherCity"].is<int>() && uspmini::validCity(o["weatherCity"].as<int>())) {
    weatherCity = o["weatherCity"].as<int>();
    weatherId = 0;
    weatherName[0] = 0;
    const auto preset = uspmini::city(weatherCity);
    lat = preset.lat;
    lon = preset.lon;
  }
  readBool(o["sunEnabled"], sunEnabled);
  readClamped(o["sunLow"], sunLow, 0, 100);
  readClamped(o["sunRise"], sunRise, 0, 120);
  readClamped(o["sunSet"], sunSet, 0, 120);
  readClamped(o["sunOverlap"], sunOverlap, 0, 2);
}

// Second weather place: null removes it, a valid place replaces it, and
// anything else keeps the old one. Settings saved by older firmware have
// no such key, so they keep the default: no second place.
void ClockSettings::weather2FromJson(JsonVariantConst loc) {
  if (loc.isNull()) {
    weather2Name[0] = 0;
    weather2Id = 0;
    weather2Lat = weather2Lon = 0;
    return;
  }
  if (!validWeatherLocation(loc.as<JsonObjectConst>())) return;
  auto label = loc["label"].as<JsonString>();
  memcpy(weather2Name, label.c_str(), label.size()+1);
  weather2Id = loc["id"];
  weather2Lat = loc["lat"];
  weather2Lon = loc["lon"];
}

bool ClockSettings::fromJson(JsonObjectConst o) {
  if (!textFromJson(o)) return false;
  screensFromJson(o);
  alertFromJson(o);
  powerFromJson(o);
  weatherFromJson(o);
  readClamped(o["miniWeatherLayout"], miniWeatherLayout, 0, 2);
  if (!o["weather2Location"].isUnbound()) weather2FromJson(o["weather2Location"]);
  readBool(o["miniBetaUpdates"], miniBetaUpdates);
  return true;
}

// ===========================================================================
// Physical button slice
// ===========================================================================
// ===========================================================================
// Web UI password slice
// ===========================================================================
bool AuthSettings::setDefaults() {
  const bool u=uspmini::checkedText(user,DEFAULT_AUTH_USER,strlen(DEFAULT_AUTH_USER));
  const bool p=uspmini::checkedText(pass,"",0);
  return u&&p;
}

void AuthSettings::toJson(JsonObject o, bool includeSecrets) const {
  // "enabled" is no setting any more: it mirrors the password. It is still
  // written (and sent to the page) so that older firmware, which reads it, and
  // older pages treat a locked device as locked.
  o["enabled"] = pass.length() > 0;
  o["user"]    = user;
  o["passSet"] = pass.length() > 0;
  if (includeSecrets) o["pass"] = pass;
}

// One parser for the stored file, a save from the page and an import.
// A stored password is what locks the page. Rules:
//  - "removePass": true takes the password off. It is the only way to do so;
//    a blank "pass" keeps the stored one, as everywhere else in this file.
//  - "enabled": false next to a "pass" means that password was never in force
//    (older firmware let you store one with the box unticked). It is ignored,
//    so an update does not start locking a device whose owner may have
//    forgotten it. On its own, "enabled" (true or false) changes nothing: an
//    old page or script cannot unlock or lock the device with it.
//  - A password with no "enabled" key counts (a hand-edited file).
bool AuthSettings::fromJson(JsonObjectConst o) {
  // Retain legacy disabled-password semantics; reject malformed input
  // instead of interpreting it as an unlocked Web UI.
  for(const char* k:{"enabled","removePass","passSet"})
    if(!o[k].isUnbound()&&!o[k].is<bool>())return false;
  for(const char* k:{"user","pass"})
    if(!o[k].isUnbound()&&!o[k].is<const char*>())return false;
  if(o["user"].is<const char*>()){
    const JsonString v=o["user"].as<JsonString>();
    if(!uspmini::checkedText(user,v.c_str(),v.size()))return false;
  }
  if(o["removePass"]|false){
    if(!uspmini::checkedText(pass,"",0))return false;
  }
  const bool neverInForce=o["enabled"].is<bool>()&&!o["enabled"].as<bool>();
  if(!neverInForce&&o["pass"].is<const char*>()){
    const JsonString v=o["pass"].as<JsonString>();
    if(v.size()&&!uspmini::checkedText(pass,v.c_str(),v.size()))return false;
  }
  if(user.length()>=MAX_AUTH_USER_LEN)user.remove(MAX_AUTH_USER_LEN-1);
  if(pass.length()>=MAX_AUTH_PASS_LEN)pass.remove(MAX_AUTH_PASS_LEN-1);
  if(!user.length()&&!uspmini::checkedText(user,DEFAULT_AUTH_USER,strlen(DEFAULT_AUTH_USER)))return false;
  return true;
}

// ===========================================================================
// MQTT / Home Assistant slice
// ===========================================================================
void MqttSettings::setDefaults() {
  enabled = false;
  discovery = true;
  port = uspmini::kMqttDefaultPort;
  host[0] = user[0] = pass[0] = topic[0] = 0;
}

void MqttSettings::toJson(JsonObject o, bool includeSecrets) const {
  o["enabled"] = enabled;
  o["host"] = host;
  o["port"] = port;
  o["user"] = user;
  o["passSet"] = pass[0] != 0;
  if (includeSecrets) o["pass"] = pass;
  o["topic"] = topic;
  o["discovery"] = discovery;
}

// True when the text value `v` is left out, or is a text that passes `ok`.
static bool mqttText(JsonVariantConst v, bool (*ok)(const char*)) {
  return v.isUnbound() || (v.is<const char*>() && ok(v.as<const char*>()));
}
static bool mqttUser(const char* s) { return uspmini::mqttValidCredential(s, uspmini::kMqttUserSize); }
static bool mqttPass(const char* s) { return uspmini::mqttValidCredential(s, uspmini::kMqttPassSize); }
static bool mqttHostOrEmpty(const char* s) { return !s[0] || uspmini::mqttValidHost(s); }

// The "mqtt" object is checked as a whole: one wrong value and nothing of
// it is taken. Every key may be left out (it then keeps the stored value).
bool MqttSettings::valid(JsonObjectConst o) {
  if (o.isNull()) return false;
  for (const char* k : {"enabled", "discovery", "removePass"})
    if (!o[k].isUnbound() && !o[k].is<bool>()) return false;
  if (!o["port"].isUnbound() &&
      !(o["port"].is<long>() && uspmini::mqttValidPort(o["port"].as<long>()))) return false;
  return mqttText(o["host"], mqttHostOrEmpty) && mqttText(o["user"], mqttUser) &&
         mqttText(o["pass"], mqttPass) && mqttText(o["topic"], uspmini::mqttValidTopic);
}

// True when both hold the same MQTT settings.
static bool sameMqtt(const MqttSettings& a, const MqttSettings& b) {
  return a.enabled == b.enabled && a.discovery == b.discovery && a.port == b.port &&
         !strcmp(a.host, b.host) && !strcmp(a.user, b.user) &&
         !strcmp(a.pass, b.pass) && !strcmp(a.topic, b.topic);
}

// Takes a checked "mqtt" object. A missing or empty "pass" keeps the stored
// password (the web page never receives it); "removePass": true deletes it.
bool MqttSettings::fromJson(JsonObjectConst o) {
  if (!valid(o)) return false;
  const MqttSettings before = *this;
  enabled = o["enabled"] | enabled;
  discovery = o["discovery"] | discovery;
  port = uint16_t(o["port"] | long(port));
  if (o["host"].is<const char*>()) strlcpy(host, o["host"].as<const char*>(), sizeof(host));
  if (o["user"].is<const char*>()) strlcpy(user, o["user"].as<const char*>(), sizeof(user));
  if (o["topic"].is<const char*>()) strlcpy(topic, o["topic"].as<const char*>(), sizeof(topic));
  const char* newPass = o["pass"] | "";
  if (newPass[0]) strlcpy(pass, newPass, sizeof(pass));
  else if (o["removePass"] | false) pass[0] = 0;
  // The page sends all settings with every save: only a real change opens
  // the broker connection again.
  if (!sameMqtt(before, *this)) ++revision;
  return true;
}

// ===========================================================================
// Panel colour slice
// ===========================================================================
void DisplaySettings::setDefaults() {
  colorOrder = DEFAULT_COLOR_ORDER;
  invert     = DEFAULT_COLOR_INVERT;
  rGain = gGain = bGain = DEFAULT_COLOR_GAIN;
}

void DisplaySettings::toJson(JsonObject o) const {
  o["colorOrder"] = (colorOrder == COLOR_ORDER_RGB) ? "rgb"
                  : (colorOrder == COLOR_ORDER_BGR) ? "bgr" : "auto";
  o["invert"] = invert;
  o["rGain"]  = rGain;
  o["gGain"]  = gGain;
  o["bGain"]  = bGain;
}

void DisplaySettings::fromJson(JsonObjectConst o) {
  if (o["colorOrder"].is<const char*>()) {
    const char* c=o["colorOrder"];
    colorOrder=!strcasecmp(c,"rgb")?COLOR_ORDER_RGB:
               !strcasecmp(c,"bgr")?COLOR_ORDER_BGR:COLOR_ORDER_AUTO;
  }
  if (o["invert"].is<bool>()) invert = o["invert"];
  if (o["rGain"].is<int>()) rGain = constrain((int)o["rGain"], MIN_COLOR_GAIN, MAX_COLOR_GAIN);
  if (o["gGain"].is<int>()) gGain = constrain((int)o["gGain"], MIN_COLOR_GAIN, MAX_COLOR_GAIN);
  if (o["bGain"].is<int>()) bGain = constrain((int)o["bGain"], MIN_COLOR_GAIN, MAX_COLOR_GAIN);
}

// ===========================================================================
// Top-level settings
// ===========================================================================
void Settings::setDefaults() {
  wifiCount=0;
  integrityFailed=false;apBlocked=false;
  for(auto& w:wifi){
    if(!uspmini::checkedText(w.ssid,"",0)||!uspmini::checkedText(w.pass,"",0))
      integrityFailed=true;
  }
  if(!uspmini::checkedText(hostname,DEFAULT_HOSTNAME,strlen(DEFAULT_HOSTNAME))||
     !uspmini::checkedText(apSsid,DEFAULT_AP_SSID,strlen(DEFAULT_AP_SSID)))
    integrityFailed=true;
  if(!uspmini::assignApCredential(*this,DEFAULT_AP_PASS,strlen(DEFAULT_AP_PASS)))
    integrityFailed=true;

  mode = DEFAULT_MODE;

  brightness = DEFAULT_BRIGHTNESS;
  autoBrightness = false;
  backlightInverted = TFT_BL_DEFAULT_INVERTED;
  rotation = 0;

  if(!clock.setDefaults())integrityFailed=true;
  display.setDefaults();
  if(!auth.setDefaults())integrityFailed=true;
  mqtt.setDefaults();
}

// ---------------------------------------------------------------------------
static bool g_settingsMounted=false;
// True when settingsBegin() has just prepared an empty filesystem for a
// first install. loadSettings() then saves the factory defaults once.
static bool g_firstInstall=false;
static const char* TMP_PATH = "/config.json.tmp";
// A small file that says "this filesystem belongs to USP Mini". Every save
// and every good load writes it, so a volume of ours is never empty.
static const char* MARKER_PATH = "/usp-mini";
// Text that every LittleFS volume keeps near the start of block 0 or 1.
static const char LFS_MAGIC[] = "littlefs";

bool settingsMounted(){return g_settingsMounted;}

#if defined(ARDUINO_ARCH_ESP32)
// ---- ESP32-C2 (SDC2) --------------------------------------------------------
// The same rules as the ESP8266 version below, with the ESP32 file system
// calls. One rule more: CAW Clock (or another firmware used before) can
// leave its own LittleFS volume here, often nearly full of its pictures. A
// volume with files but without our marker and without a settings file is
// not ours: it is formatted, as on a first install. It holds nothing of ours
// to lose, and that firmware was replaced on purpose.
static const uint32_t LFS_BLOCK = 4096;   // LittleFS block size on the ESP32

// Look for a LittleFS volume header in the first two blocks of the
// partition. A read error counts as "header found": we never erase what we
// could not read.
static bool hasLittleFsHeader() {
  const esp_partition_t* part = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");
  if (!part) return true;
  uint8_t buf[64];
  const size_t magicLen = sizeof(LFS_MAGIC) - 1;
  for (uint32_t block = 0; block < 2; block++) {
    if (esp_partition_read(part, block * LFS_BLOCK, buf, sizeof(buf)) != ESP_OK) return true;
    for (size_t i = 0; i + magicLen <= sizeof(buf); i++)
      if (!memcmp(buf + i, LFS_MAGIC, magicLen)) return true;
  }
  return false;
}

// An empty volume, or one left by another firmware: no marker and no
// settings file.
static bool volumeIsForeign() {
  return !LittleFS.exists(MARKER_PATH) && !LittleFS.exists(CONFIG_PATH);
}

// Mount LittleFS. Formats the area only on a first install:
//  - the mount fails AND there is no LittleFS header (blank flash or data
//    left by the factory firmware), or
//  - the mount works and the volume is empty or foreign (see above).
// A volume of ours that fails to mount, or that lost its settings file,
// is left untouched: the device then stays in "CONFIG OFF" for service.
bool settingsBegin() {
  g_settingsMounted = false;
  g_firstInstall = false;
  if (LittleFS.begin(false)) {
    if (!volumeIsForeign()) return g_settingsMounted = true;
    LittleFS.end();
  } else if (hasLittleFsHeader()) {
    return false;
  }
  Serial.println("[settings] first install: formatting the filesystem");
  if (!LittleFS.format() || !LittleFS.begin(false)) return false;
  g_firstInstall = true;
  return g_settingsMounted = true;
}

#else
// ---- ESP8266 -------------------------------------------------------------------
// Look for a LittleFS volume header at the start of our flash area.
// Returns true when either of the two header blocks holds the "littlefs"
// text, which means a real LittleFS volume of ours was here.
static bool hasLittleFsHeader() {
  uint32_t buf[16];                    // first 64 bytes of a block
  const size_t magicLen = sizeof(LFS_MAGIC) - 1;
  for (uint32_t block = 0; block < 2; block++) {
    const uint32_t addr = FS_PHYS_ADDR + block * FS_PHYS_BLOCK;
    // A read error counts as "header found": we never erase what we
    // could not read.
    if (!ESP.flashRead(addr, buf, sizeof(buf))) return true;
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(buf);
    for (size_t i = 0; i + magicLen <= sizeof(buf); i++) {
      if (!memcmp(bytes + i, LFS_MAGIC, magicLen)) return true;
    }
  }
  return false;
}

// True only when the mounted volume is provably empty: exactly the two
// LittleFS header blocks are in use AND the root folder can be opened and
// lists no entries. The block count is the real safety check: info() never
// fails, a read error there gives a huge usedBytes, and a settings file
// (about 1 KB, more than the 64-byte inline limit) always takes a block of
// its own. Keep the comparison "== 2 blocks", never "<= 2". A read error
// inside root.next() looks like "no more entries", so the folder check on
// its own would not be enough.
static bool volumeIsEmpty() {
  FSInfo info;
  if(!LittleFS.info(info)||info.usedBytes!=2*info.blockSize)return false;
  Dir root=LittleFS.openDir("/");
  if(!root.rewind())return false;   // the root folder could not be opened
  return !root.next();
}

// Mount LittleFS. Formats the area only on a first install:
//  - the mount fails AND there is no LittleFS header (blank flash or data
//    left by the factory firmware), or
//  - the mount works and the volume is provably empty.
// A volume of ours that fails to mount, or that lost its settings file,
// is left untouched: the device then stays in "CONFIG OFF" for service.
bool settingsBegin() {
  g_settingsMounted=false;
  g_firstInstall=false;
  if(!LittleFS.setConfig(LittleFSConfig(false)))return false;
  if(LittleFS.begin()){
    if(!volumeIsEmpty())return g_settingsMounted=true;
    LittleFS.end();
  } else if(hasLittleFsHeader()) {
    return false;
  }
  Serial.println("[settings] first install: formatting the filesystem");
  if(!LittleFS.format()||!LittleFS.begin())return false;
  g_firstInstall=true;
  return g_settingsMounted=true;
}

#endif

// Write the marker file if it is missing. A failure is only reported,
// never fatal: the settings are already loaded or saved at this point.
static void writeMarker() {
  if(LittleFS.exists(MARKER_PATH))return;
  File f=LittleFS.open(MARKER_PATH,"w");
  if(!f||f.print("USP Mini\n")==0)Serial.println("[settings] marker not saved");
  f.close();
}

static bool saveSettingsImpl(const Settings& s);

// First install: save the factory defaults (open setup hotspot, no Wi-Fi)
// so the next boot finds a normal settings file.
static bool saveFirstInstallDefaults(Settings& s) {
  g_firstInstall=false;
  if(saveSettingsImpl(s))return true;
  s.integrityFailed=s.apBlocked=true;
  return false;
}

// Devices set up before 0.4.0 got the default network name "smalltv-XXXX"
// (XXXX from the chip number). That old default is replaced by the new one;
// a name the user chose is kept. This is only cosmetic, so a failure is
// never fatal: an empty name makes the network code use the default anyway.
static void upgradeOldHostname(Settings& s) {
  char old[16];
  snprintf(old,sizeof(old),"smalltv-%lx",static_cast<unsigned long>(platformChipId()&0xffff));
  if(s.hostname!=old&&s.hostname!="smalltv")return;
  if(!uspmini::checkedText(s.hostname,DEFAULT_HOSTNAME,strlen(DEFAULT_HOSTNAME)))
    Serial.println("[settings] network name not renamed");
}

bool loadSettings(Settings& s) {
  s.setDefaults();
  if(s.integrityFailed){s.apBlocked=true;return false;}
  // Mount success alone is not evidence of an initialized configuration.
  if(!g_settingsMounted){s.integrityFailed=s.apBlocked=true;return false;}
  if(g_firstInstall)return saveFirstInstallDefaults(s);
  File f = LittleFS.open(CONFIG_PATH, "r");
  if (!f) {
    // Arduino FS collapses missing files and media errors. Neither may
    // implicitly authorize factory defaults or an open setup network.
    s.integrityFailed=s.apBlocked=true;
    return false;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err || !doc.is<JsonObject>()) {
    s.integrityFailed=s.apBlocked=true;
    return false;
  }

  settingsApplyJson(s, doc.as<JsonObjectConst>());
  upgradeOldHostname(s);
  // On disk, an asserted enabled password must be present and nonempty.
  const auto auth=doc["auth"].as<JsonObjectConst>();
  if((!doc["auth"].isUnbound()&&auth.isNull())||
     ((auth["enabled"]|false)&&!s.auth.pass.length())||
     ((auth["passSet"]|false)&&!(auth["enabled"].is<bool>()&&!auth["enabled"].as<bool>())&&!s.auth.pass.length()))
    s.integrityFailed=true;
  if(s.integrityFailed){s.apBlocked=true;return false;}

  // Independent of String allocation, legacy invalid input stays blocked.
  if(!doc["apPass"].isUnbound()&&!settingsValidApPassword(doc["apPass"]))
    s.apBlocked=true;

  const char* previousMode=doc["mode"] | "";
  if (strcmp(previousMode,"mini")) {
    if(!uspmini::checkedText(s.clock.lang,"uk",2))s.integrityFailed=true;
    if (!s.clock.tz.length() || s.clock.tzPosix=="UTC0") {
      if(!uspmini::checkedText(s.clock.tz,DEFAULT_TZ_NAME,strlen(DEFAULT_TZ_NAME))||
         !uspmini::checkedText(s.clock.tzPosix,DEFAULT_TZ_POSIX,strlen(DEFAULT_TZ_POSIX)))
        s.integrityFailed=true;
    }
    if(s.integrityFailed){s.apBlocked=true;return false;}
  }
  writeMarker();   // protect this volume from the first-install format
  return true;
}

static bool saveSettingsImpl(const Settings& s) {
  if(!uspmini::settingsUsable(s))return false;
  JsonDocument doc;
  JsonObject root = doc.to<JsonObject>();
  settingsToJson(s, root, /*includeSecrets=*/true);

  // Never truncate the working settings when a full disk or interrupted
  // save prevents writing the replacement.
  if (!saveJsonAtomicallyVerified(LittleFS,doc,CONFIG_PATH,TMP_PATH))return false;
  writeMarker();
  return true;
}

bool saveSettings(const Settings& s){
  return saveSettingsImpl(s);
}
static bool factoryResetImpl(Settings& s) {
  if(!settingsMounted())return false;
  return uspmini::factoryResetAtomically(s,saveSettingsImpl);
}

bool factoryReset(Settings& s){
  return factoryResetImpl(s);
}


// ---------------------------------------------------------------------------
void settingsToJson(const Settings& s, JsonObject root, bool includeSecrets) {
  root["hostname"]   = s.hostname;

  // WiFi networks. Passwords only reach the config file, never the web API.
  JsonArray wf = root["wifi"].to<JsonArray>();
  for (uint8_t i = 0; i < s.wifiCount; i++) {
    JsonObject e = wf.add<JsonObject>();
    e["ssid"]    = s.wifi[i].ssid;
    e["passSet"] = s.wifi[i].pass.length() > 0;
    if (includeSecrets) e["pass"] = s.wifi[i].pass;
  }
  // Legacy mirror of the primary network, kept for one release so a firmware
  // downgrade still finds its WiFi in config.json.
  if(s.wifiCount)root["staSsid"]=s.wifi[0].ssid;
  else root["staSsid"]="";
  root["staPassSet"] = s.wifiCount && s.wifi[0].pass.length() > 0;
  root["apSsid"]     = s.apSsid;
  root["apPassSet"]  = s.apBlocked || s.apPass.length() > 0;
  if (includeSecrets) {
    if(s.wifiCount)root["staPass"]=s.wifi[0].pass;
    else root["staPass"]="";
    root["apPass"]   = s.apPass;
  }

  // Mode + shared HTTP/display
  root["mode"] = "mini";
  root["brightness"]        = s.brightness;
  root["autoBrightness"]    = s.autoBrightness;
  root["backlightInverted"] = s.backlightInverted;
  root["rotation"]          = s.rotation;

  // Feature slices
  s.clock.toJson(root["clock"].to<JsonObject>(), includeSecrets);
  s.display.toJson(root["display"].to<JsonObject>());
  s.auth.toJson(root["auth"].to<JsonObject>(), includeSecrets);
#if USP_MINI_MQTT
  s.mqtt.toJson(root["mqtt"].to<JsonObject>(), includeSecrets);
#endif
}

// Apply only the keys that are present (partial update friendly). Accepts both
// the nested layout and the legacy flat layout (feature keys at the top level).
bool settingsValidApPassword(JsonVariantConst value) {
  if(!value.is<const char*>())return false;
  const JsonString text=value.as<JsonString>();
  return uspmini::validApPassword(text.c_str(),text.size());
}

void settingsApplyJson(Settings& s, JsonObjectConst root) {
  if(s.integrityFailed)return;
  if(!uspmini::optionalText(root["hostname"])||!uspmini::optionalText(root["apSsid"])||
     (!root["hostname"].isUnbound()&&!uspmini::jsonText(s.hostname,root["hostname"]))||
     !uspmini::applyWifiSettings(s,root)||
     (!root["apSsid"].isUnbound()&&!uspmini::jsonText(s.apSsid,root["apSsid"]))){
    s.integrityFailed=true;return;
  }
  if(s.apSsid=="SmallTV-Setup"||!s.apSsid.length())
    if(!uspmini::checkedText(s.apSsid,DEFAULT_AP_SSID,strlen(DEFAULT_AP_SSID))){
      s.integrityFailed=true;return;
    }
  // Invalid submissions never replace an existing credential.
  if(settingsValidApPassword(root["apPass"])){
    const JsonString pass=root["apPass"].as<JsonString>();
    uspmini::assignApCredential(s,pass.c_str(),pass.size());
  }

  s.mode = MODE_MINI;

  if (root["brightness"].is<int>())         s.brightness = constrain((int)root["brightness"], 0, 100);
  if (root["autoBrightness"].is<bool>())    s.autoBrightness = root["autoBrightness"];
  if (root["backlightInverted"].is<bool>()) s.backlightInverted = root["backlightInverted"];
  if (root["rotation"].is<int>())           s.rotation = (uint8_t)(((int)root["rotation"]) & 3);

  // Nested settings objects; each is applied only when present.
  if(!root["clock"].isUnbound()&&
     (!root["clock"].is<JsonObjectConst>()||!s.clock.fromJson(root["clock"].as<JsonObjectConst>())))
    s.integrityFailed=true;
  if (root["display"].is<JsonObjectConst>()) s.display.fromJson(root["display"].as<JsonObjectConst>());
  if(!root["auth"].isUnbound()&&
     (!root["auth"].is<JsonObjectConst>()||!s.auth.fromJson(root["auth"].as<JsonObjectConst>())))
    s.integrityFailed=true;
#if USP_MINI_MQTT
  // A wrong "mqtt" object is refused by the web page check before this;
  // in a stored file it is left out, so a broken MQTT setting never stops
  // the panel from starting.
  if (root["mqtt"].is<JsonObjectConst>()) s.mqtt.fromJson(root["mqtt"].as<JsonObjectConst>());
#endif

  // The sun schedule and the light sensor each pick the brightness alone: not
  // both. Whichever this save turned on wins; if both arrive on (or both were
  // already stored), the sun schedule wins.
  if (s.autoBrightness && s.clock.sunEnabled) {
    JsonObjectConst c = root["clock"].as<JsonObjectConst>();
    bool autoNew = root["autoBrightness"].is<bool>() && root["autoBrightness"].as<bool>();
    bool sunNew = c["sunEnabled"].is<bool>() && c["sunEnabled"].as<bool>();
    if (autoNew && !sunNew) s.clock.sunEnabled = false;
    else s.autoBrightness = false;
  }
}
