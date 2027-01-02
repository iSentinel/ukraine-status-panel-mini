#include "Settings.h"
#include "ChipWifi.h"
#include "MiniCryptoRates.h"
#include "MiniApPolicy.h"
#include "MiniSettingsIntegrity.h"
#include "MiniFactoryReset.h"
#include "MiniWifiSettingsApply.h"
#include "MiniCities.h"
#include "MiniScreenOrder.h"
#include "MiniScreenPlan.h"
#include "MiniTheme.h"
#include "MiniRegionalEvidence.h"
#include "MiniStatusDots.h"
#include "MiniPowerIds.h"
#include "MiniPowerLayout.h"
#include "MiniShelly.h"
#include "MiniSvitlobot.h"
#include "AtomicJson.h"
#include "MiniJsonText.h"
#include "MiniNews.h"
#include "MiniZoneClockJson.h"
#include "Platform.h"   // platformChipId(): recognise the old default network name
#include "MiniFlashText.h"   // USP_SNPRINTF(): format texts stay in flash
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

#if USP_MINI_AIDA64
// The settings key of one kind of colour limit of the PC screen
// (uspmini::AidaLimit), as USP_KEY() gives it on this chip.
#if defined(ARDUINO) && defined(ARDUINO_ARCH_ESP8266)
using AidaKey = const __FlashStringHelper*;
#else
using AidaKey = const char*;
#endif
static AidaKey aidaLimitKey(unsigned kind) {
  switch (kind) {
    case uspmini::kAidaLimitLoad: return USP_KEY("load");
    case uspmini::kAidaLimitCpu: return USP_KEY("cpu");
    case uspmini::kAidaLimitGpu: return USP_KEY("gpu");
    default: return USP_KEY("drive");
  }
}
#endif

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
  if(color!=uspmini::kNoOwnColor)USP_SNPRINTF(out,sizeof(out),"#%06x",unsigned(color&0xFFFFFF));
  return out;
}
// JSON names of the clock screen parts, in uspmini::ClockRole order.
static const char* const kClockRoleKeys[uspmini::kClockRoleCount]={
    "digits","colon","seconds","date","city","second"};

using uspmini::flashPart;
/** A saved choice of a function (MiniFunctions.h) that is one whole number:
 *  everything the settings need to know about it. */
struct FunctionNumber {
  char jsonKey[10];                  // its name in the JSON of the settings
  char refusalText[22];              // the answer to a save with a wrong number
  uint8_t ClockSettings::*value;
  bool (*valid)(int);
  uint8_t initial;                   // on a new panel
};
// In flash: the two texts are used there, the rest is read with flashPart().
static const FunctionNumber kFunctionNumbers[] PROGMEM={
    {"miniFuel","Invalid fuel chains",&ClockSettings::miniFuelList,uspmini::validFuelList,
     uspmini::kFuelDefault},
};
const char* ClockSettings::refusedFunctionNumber(JsonObjectConst o) {
  for(const FunctionNumber& row:kFunctionNumbers) {
    const JsonVariantConst given=o[USP_KEY_IN_FLASH(row.jsonKey)];
    if(given.isUnbound())continue;
    if(!given.is<int>()||!flashPart(&row.valid)(given.as<int>()))return row.refusalText;
  }
  return nullptr;
}

bool ClockSettings::validPowerLocation(JsonObjectConst loc) {
  if(loc.isNull()||!loc[USP_KEY("operator")].is<const char*>()||!loc[USP_KEY("group")].is<const char*>())return false;
  auto op=loc[USP_KEY("operator")].as<JsonString>(), group=loc[USP_KEY("group")].as<JsonString>();
  if(!op.c_str()||!group.c_str()||strlen(op.c_str())!=op.size()||strlen(group.c_str())!=group.size())return false;
  return (op.size()==0&&group.size()==0)||
      uspmini::validPowerChoice(op.c_str(),group.c_str());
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
#if USP_MINI_OWN_SCREENS
  for (uspmini::OwnScreen& own : c.miniOwn) own = uspmini::OwnScreen();
#endif
  c.miniScreenPlan = {};     // one time for all, nothing pinned, no events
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
  c.miniMapViews = uspmini::kMapViewUkraine;   // the map as it always was
  c.miniMapKinds = false;
  c.miniMapOccupied = false;
  c.miniMapRegion = 0;
  c.miniTimeFormat = 2;
  c.miniDateFormat = 2;
  c.miniAlertDuration = true;
  c.miniAlertFrame = false;
  c.miniTheme = 0;
  c.miniDotsOff = 0;       // every status dot is shown
  c.miniBackground = kDefaultBackground;
  c.miniSecondsPosition = 0;   // as before 0.5.3
  c.miniClockFace = 0;
  for (uint32_t& color : c.miniClockColors) color = uspmini::kNoOwnColor;
  c.miniCurrencySource = uint8_t(uspmini::CurrencySource::Privat);
  c.miniCurrencyList = uspmini::kCurrencyDefault;
  c.miniCoinList = uspmini::kAllCoins;
  for(const FunctionNumber& row:kFunctionNumbers)
    c.*flashPart(&row.value)=flashPart(&row.initial);
  c.miniSportsViews = uspmini::kSportsViewsDefault;
  c.miniFootball = uint8_t(uspmini::Football::ChampionsLeague);
  c.miniSportsRemind = 0;
  c.miniEvents = "";
  c.miniMeds = "";
  c.miniMedsPrivate = false;
  c.miniForecastDays = 0;
  c.miniAirOn = false;     // one more request an hour: the owner switches it on
  c.miniWeatherLines = uspmini::kWeatherAllLines;
  c.miniWeatherMotion = false;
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
  c.miniSaveNight = false;
  c.miniSaveBattery = 0;
  c.miniSaveLevel = uspmini::kSavingLevelDefault;
  c.miniCurfewOn = false;          // the owner types the local hours first
  c.miniCurfewStartMin = 0;        // 00:00
  c.miniCurfewEndMin = 5 * 60;     // 05:00
  const auto preset=uspmini::city(c.weatherCity);
  c.lat=preset.lat;
  c.lon=preset.lon;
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
  miniHistory = false;       // writes to flash: the owner switches it on
  return tzOk&&posixOk&&langOk;
}

// Time zone, language, weather place and which screens are shown.
static void placeToJson(const ClockSettings& c, JsonObject o) {
  o[USP_KEY("tz")]           = c.tz;
  o[USP_KEY("tzPosix")]      = c.tzPosix;
  o[USP_KEY("lang")]         = c.lang;
  if (uspmini::validCity(c.weatherCity)) {
    o[USP_KEY("weatherCity")] = c.weatherCity;
  } else {
    auto place = o[USP_KEY("weatherLocation")].to<JsonObject>();
    place[USP_KEY("id")] = c.weatherId;
    place[USP_KEY("label")] = c.weatherName;
    place[USP_KEY("lat")] = c.lat;
    place[USP_KEY("lon")] = c.lon;
  }
  if (c.weather2Name[0]) {
    auto place = o[USP_KEY("weather2Location")].to<JsonObject>();
    place[USP_KEY("id")] = c.weather2Id;
    place[USP_KEY("label")] = c.weather2Name;
    place[USP_KEY("lat")] = c.weather2Lat;
    place[USP_KEY("lon")] = c.weather2Lon;
  } else {
    o[USP_KEY("weather2Location")] = nullptr;
  }
  o[USP_KEY("miniWeatherLayout")] = c.miniWeatherLayout;
  const String list = uspmini::writeScreenList(c.miniScreenOrder, c.miniScreens, c.miniScreenPlan.seconds);
  if (list.length()) o[USP_KEY("miniScreenList")] = list;
  // For firmware 0.7.0 and older, which knows only these:
  o[USP_KEY("miniScreens")]  = uint16_t(c.miniScreens);
  uspmini::writeScreenOrder(o[USP_KEY("miniScreenOrder")].to<JsonArray>(),c.miniScreenOrder);
}
// Rotation, alerts and the look of the clock screen.
static void alertsToJson(const ClockSettings& c, JsonObject o) {
  o[USP_KEY("miniRotateSec")] = c.miniRotateSec;
#if USP_MINI_SMART_ROTATION
  uspmini::writeScreenPlan(o[USP_KEY("miniRotation")].to<JsonObject>(), c.miniScreenPlan);
#endif
#if USP_MINI_OWN_SCREENS
  uspmini::writeOwnScreens(o[USP_KEY("miniOwn")].to<JsonArray>(), c.miniOwn,
                          c.miniScreenOrder, c.miniScreens);
#endif
  o[USP_KEY("miniAlertPriority")] = c.miniAlertPriority;
  o[USP_KEY("miniAlertInRotation")] = c.miniAlertInRotation;
  o[USP_KEY("miniAlerts")] = c.miniAlertsOn;
  o[USP_KEY("miniOffAbroad")] = c.miniOffAbroad;
  o[USP_KEY("miniAlertRegion")] = c.miniAlertRegion;
  auto district=o[USP_KEY("miniDistrict")].to<JsonObject>();
  district[USP_KEY("key")]=c.miniDistrictKey;
  district[USP_KEY("name")]=c.miniDistrictName;
  auto map=o[USP_KEY("miniMap")].to<JsonObject>();
  map[USP_KEY("views")]=c.miniMapViews;
  map[USP_KEY("kinds")]=c.miniMapKinds;
  map[USP_KEY("region")]=c.miniMapRegion;
  map[USP_KEY("occupied")]=c.miniMapOccupied;
  o[USP_KEY("miniTimeFormat")] = c.miniTimeFormat;
  o[USP_KEY("miniDateFormat")] = c.miniDateFormat;
  o[USP_KEY("miniAlertDuration")] = c.miniAlertDuration;
  o[USP_KEY("miniAlertFrame")] = c.miniAlertFrame;
  o[USP_KEY("miniDotsOff")] = c.miniDotsOff;
}
// Colours, currency, forecast and the look of the Power screen.
static void lookToJson(const ClockSettings& c, JsonObject o) {
  char color[12];
#if USP_MINI_THEMES
  o[USP_KEY("miniTheme")] = c.miniTheme;
#endif
  o[USP_KEY("miniBackground")] = colorText(c.miniBackground, color);
  o[USP_KEY("miniSecondsPosition")] = c.miniSecondsPosition;
  o[USP_KEY("miniClockFace")] = c.miniClockFace;
  auto colors = o[USP_KEY("miniClockColors")].to<JsonObject>();
  for (int i = 0; i < uspmini::kClockRoleCount; i++)
    colors[kClockRoleKeys[i]] = colorText(c.miniClockColors[i], color);
  auto currency = o[USP_KEY("miniCurrency")].to<JsonObject>();
  currency[USP_KEY("source")] = c.miniCurrencySource;
  currency[USP_KEY("list")] = c.miniCurrencyList;
  currency[USP_KEY("crypto")] = c.miniCoinList;
  for(const FunctionNumber& row:kFunctionNumbers)
    o[USP_KEY_IN_FLASH(row.jsonKey)]=c.*flashPart(&row.value);
  auto sports = o[USP_KEY("miniSports")].to<JsonObject>();
  sports[USP_KEY("views")] = c.miniSportsViews;
  sports[USP_KEY("football")] = c.miniFootball;
  sports[USP_KEY("remind")] = c.miniSportsRemind;
#if USP_MINI_EVENTS
  o[USP_KEY("miniEvents")] = c.miniEvents;
#endif
#if USP_MINI_MEDS
  o[USP_KEY("miniMeds")] = c.miniMeds;
  o[USP_KEY("miniMedsPrivate")] = c.miniMedsPrivate;
#endif
  o[USP_KEY("miniForecastDays")] = c.miniForecastDays;
  o[USP_KEY("miniAirOn")] = c.miniAirOn;
  o[USP_KEY("miniWeatherLines")] = c.miniWeatherLines;
  o[USP_KEY("miniWeatherMotion")] = c.miniWeatherMotion;
  o[USP_KEY("miniPowerLayout")] = c.miniPowerLayout;
  o[USP_KEY("miniPowerLargeCells")] = c.miniPowerLargeCells;
  o[USP_KEY("miniPowerShowProgress")] = c.miniPowerShowProgress;
  o[USP_KEY("miniPowerShowNote")] = c.miniPowerShowNote;
}
// Outage group, Shelly, SvitloBot (its key only with `includeSecrets`)
// and the second clock.
static void devicesToJson(const ClockSettings& c, JsonObject o, bool includeSecrets) {
  auto power=o[USP_KEY("miniPower")].to<JsonObject>();
  power[USP_KEY("operator")]=c.miniPowerOperator;
  power[USP_KEY("group")]=c.miniPowerGroup;
  auto shelly=o[USP_KEY("miniShelly")].to<JsonObject>();
  shelly[USP_KEY("host")]=c.miniShellyHost;
  shelly[USP_KEY("type")]=c.miniShellyType;
  shelly[USP_KEY("phase")]=c.miniShellyPhase;
#if USP_MINI_POWER
  auto svitlo=o[USP_KEY("miniSvitlobot")].to<JsonObject>();
  svitlo[USP_KEY("mode")]=c.miniSvitlobotMode;
  svitlo[USP_KEY("keySet")]=c.miniSvitlobotKey[0]!=0;
  if(includeSecrets)svitlo[USP_KEY("key")]=c.miniSvitlobotKey;
  svitlo[USP_KEY("offSec")]=c.miniSvitlobotOffSec;
  svitlo[USP_KEY("host")]=c.miniSvitlobotHost;
#endif  // USP_MINI_POWER
  auto second=o[USP_KEY("clock2")].to<JsonObject>();
  second[USP_KEY("tz")]=c.clock2Tz;
  second[USP_KEY("tzPosix")]=c.clock2Posix;
  second[USP_KEY("label")]=c.clock2Label;
#if USP_MINI_WORLD_CLOCK
  auto world=o[USP_KEY("worldClocks")].to<JsonArray>();   // only the clocks in use
  for(const auto& w:c.worldClocks) {
    if(!w.posix[0])continue;
    auto one=world.add<JsonObject>();
    one[USP_KEY("tz")]=w.tz;
    one[USP_KEY("tzPosix")]=w.posix;
    one[USP_KEY("label")]=w.label;
  }
#endif
}
// Night schedule, curfew hours, coordinates and the sun schedule.
static void lightToJson(const ClockSettings& c, JsonObject o) {
  o[USP_KEY("nightEnabled")] = c.nightEnabled;
  char hhmm[6];
  minToHhmm(c.nightStartMin,hhmm);o[USP_KEY("nightStart")]=hhmm;
  minToHhmm(c.nightEndMin,hhmm);o[USP_KEY("nightEnd")]=hhmm;
  o[USP_KEY("nightLevel")]   = c.nightLevel;
#if USP_MINI_SAVING
  o[USP_KEY("miniSaveNight")] = c.miniSaveNight;
  o[USP_KEY("miniSaveBattery")] = c.miniSaveBattery;
  o[USP_KEY("miniSaveLevel")] = c.miniSaveLevel;
#endif
  o[USP_KEY("miniCurfewOn")] = c.miniCurfewOn;
  minToHhmm(c.miniCurfewStartMin,hhmm);o[USP_KEY("miniCurfewStart")]=hhmm;
  minToHhmm(c.miniCurfewEndMin,hhmm);o[USP_KEY("miniCurfewEnd")]=hhmm;
  o[USP_KEY("lat")]          = c.lat;
  o[USP_KEY("lon")]          = c.lon;
  o[USP_KEY("sunEnabled")]   = c.sunEnabled;
  o[USP_KEY("sunLow")]       = c.sunLow;
  o[USP_KEY("sunRise")]      = c.sunRise;
  o[USP_KEY("sunSet")]       = c.sunSet;
  o[USP_KEY("sunOverlap")]   = c.sunOverlap;
}

// Writes the settings as JSON for the config file, the export and the web
// page. The keys keep the order they always had.
void ClockSettings::toJson(JsonObject o, bool includeSecrets) const {
  placeToJson(*this, o);
  alertsToJson(*this, o);
  lookToJson(*this, o);
  devicesToJson(*this, o, includeSecrets);
  lightToJson(*this, o);
  o[USP_KEY("miniBetaUpdates")] = miniBetaUpdates;   // update check: test versions too
  o[USP_KEY("miniHistory")] = miniHistory;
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
  return uspmini::validCurrencySource(v[USP_KEY("source")] | -1) &&
         uspmini::validCurrencyList(v[USP_KEY("list")] | -1) &&
         uspmini::validCoinList(v[USP_KEY("crypto")]);
}
// The currency screen choices: all supplied values must be valid, otherwise none
// is taken (false). No object at all keeps the settings and is fine (true).
bool ClockSettings::currencyFromJson(JsonVariantConst v) {
  if (v.isNull()) return true;
  if (!validCurrency(v)) return false;
  miniCurrencySource = uint8_t(v[USP_KEY("source")].as<int>());
  miniCurrencyList = uint8_t(v[USP_KEY("list")].as<int>());
  miniCoinList = v[USP_KEY("crypto")] | uint32_t(uspmini::kAllCoins);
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
  return !o.isNull() && fitsChecked(miniDistrictKey, o[USP_KEY("key")], validUtf8Text) &&
         fitsChecked(miniDistrictName, o[USP_KEY("name")], validUtf8Text);
}
bool ClockSettings::districtFromJson(JsonObjectConst o) {
  if (!validDistrict(o)) return false;
  copyText(miniDistrictKey, o[USP_KEY("key")]);
  copyText(miniDistrictName, o[USP_KEY("name")]);
  return true;
}

// Shelly meter: an IPv4 address (or "" for off), a known model and a phase.
// Checked as a whole, so a bad object changes nothing.
bool ClockSettings::validShelly(JsonObjectConst o) {
  if (o.isNull() || !o[USP_KEY("host")].is<const char*>() || !o[USP_KEY("type")].is<int>() ||
      !o[USP_KEY("phase")].is<int>()) return false;
  const char* host = o[USP_KEY("host")];
  const int type = o[USP_KEY("type")], phase = o[USP_KEY("phase")];
  return (!host[0] || uspmini::validShellyHost(host)) && type >= 0 &&
         type < uspmini::kShellyTypeCount && phase >= 0 && phase <= 2;
}
bool ClockSettings::shellyFromJson(JsonObjectConst o) {
  if (!validShelly(o)) return false;
  strlcpy(miniShellyHost, o[USP_KEY("host")].as<const char*>(), sizeof(miniShellyHost));
  miniShellyType = uint8_t(o[USP_KEY("type")].as<int>());
  miniShellyPhase = uint8_t(o[USP_KEY("phase")].as<int>());
  return true;
}

#if USP_MINI_POWER
// SvitloBot: {"mode": 0..3, "offSec": 60..300, "key": "...", "host": IPv4
// address or ""}. A missing "host" keeps the stored one. Checked as a
// whole, so a bad object changes nothing. A missing or empty "key" keeps the
// stored one (the web page never receives it, so it sends none back);
// "removeKey": true deletes it.
bool ClockSettings::validSvitlobot(JsonObjectConst o) {
  if (o.isNull() || !o[USP_KEY("mode")].is<int>() || !o[USP_KEY("offSec")].is<int>()) return false;
  if (!uspmini::validSvitlobotMode(o[USP_KEY("mode")].as<int>()) ||
      !uspmini::validSvitlobotOffSec(o[USP_KEY("offSec")].as<int>())) return false;
  const char* key = o[USP_KEY("key")] | "";
  const char* host = o[USP_KEY("host")] | "";
  return (!key[0] || uspmini::validSvitlobotKey(key)) &&
         (!host[0] || uspmini::validShellyHost(host));   // any IPv4 address
}
bool ClockSettings::svitlobotFromJson(JsonObjectConst o) {
  if (!validSvitlobot(o)) return false;
  const char* key = o[USP_KEY("key")] | "";
  if (o[USP_KEY("host")].is<const char*>())
    strlcpy(miniSvitlobotHost, o[USP_KEY("host")].as<const char*>(), sizeof(miniSvitlobotHost));
  miniSvitlobotMode = uint8_t(o[USP_KEY("mode")].as<int>());
  miniSvitlobotOffSec = uint16_t(o[USP_KEY("offSec")].as<int>());
  if (key[0]) strlcpy(miniSvitlobotKey, key, sizeof(miniSvitlobotKey));
  else if (o[USP_KEY("removeKey")] | false) miniSvitlobotKey[0] = 0;
  return true;
}

#endif  // USP_MINI_POWER
bool ClockSettings::validWeatherLocation(JsonObjectConst loc) {
  auto label = loc[USP_KEY("label")].as<JsonString>();
  if (!label || !label.size() || label.size() >= sizeof(weatherName) ||
      !loc[USP_KEY("id")].is<uint32_t>() || !loc[USP_KEY("lat")].is<double>() ||
      !loc[USP_KEY("lon")].is<double>()) return false;
  const double lat = loc[USP_KEY("lat")], lon = loc[USP_KEY("lon")];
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
  if(!uspmini::optionalText(o[USP_KEY("tz")])||!uspmini::optionalText(o[USP_KEY("tzPosix")])||
     !uspmini::optionalText(o[USP_KEY("lang")]))return false;
  if(!o[USP_KEY("tz")].isUnbound()&&!uspmini::jsonText(tz,o[USP_KEY("tz")]))return false;
  if(!o[USP_KEY("tzPosix")].isUnbound()&&!uspmini::jsonText(tzPosix,o[USP_KEY("tzPosix")]))return false;
  if(o[USP_KEY("lang")].isUnbound())return true;
  const auto v=o[USP_KEY("lang")].as<JsonString>();
  if(!v.c_str()||strlen(v.c_str())!=v.size())return false;
  const bool known=!strcmp(v.c_str(),"uk")||!strcmp(v.c_str(),"en")||!strcmp(v.c_str(),"ru");
  return !known||uspmini::checkedText(lang,v.c_str(),v.size());
}

// Night mode, clock look, colours and which screens rotate.
uspmini::ScreenMask ClockSettings::builtScreens() const {
  uspmini::ScreenMask screens = miniScreens;
#if USP_MINI_OWN_SCREENS
  for (unsigned i = 0; i < uspmini::kOwnScreens; ++i)
    if (!miniOwn[i].layout.length()) screens &= ~uspmini::ownBit(i);
#endif
  return screens;
}

bool ClockSettings::sameTexts(const ClockSettings& other) const {
#if USP_MINI_OWN_SCREENS
  for (unsigned i = 0; i < uspmini::kOwnScreens; ++i)
    if (!uspmini::sameNetworkText(miniOwn[i].layout, other.miniOwn[i].layout)) return false;
#endif
  return uspmini::sameNetworkText(miniEvents, other.miniEvents) &&
         uspmini::sameNetworkText(miniMeds, other.miniMeds) &&
         uspmini::sameNetworkText(tz, other.tz) &&
         uspmini::sameNetworkText(tzPosix, other.tzPosix) &&
         uspmini::sameNetworkText(lang, other.lang);
}

bool ClockSettings::ownNeeds(char first, char last) const {
#if USP_MINI_OWN_SCREENS
  for (unsigned i = 0; i < uspmini::kOwnScreens; ++i)
    if ((miniScreens & uspmini::ownBit(i)) &&
        uspmini::ownHasKind(miniOwn[i].layout.c_str(), first, last)) return true;
#else
  (void)first; (void)last;
#endif
  return false;
}

bool ClockSettings::wantsHomeValues() const {
  return (miniScreens & uspmini::kWidgetsPageMask) || ownNeeds('1', '4');
}

bool ClockSettings::screensFromJson(JsonObjectConst o) {
  readBool(o[USP_KEY("nightEnabled")], nightEnabled);
  if (o[USP_KEY("nightStart")].is<const char*>()) nightStartMin = hhmmToMin(o[USP_KEY("nightStart")], nightStartMin);
  if (o[USP_KEY("nightEnd")].is<const char*>())   nightEndMin = hhmmToMin(o[USP_KEY("nightEnd")], nightEndMin);
  readClamped(o[USP_KEY("nightLevel")], nightLevel, 0, 100);
#if USP_MINI_SAVING
  readBool(o[USP_KEY("miniSaveNight")], miniSaveNight);
  readValid(o[USP_KEY("miniSaveBattery")], miniSaveBattery, uspmini::validSavingCharge);
  readValid(o[USP_KEY("miniSaveLevel")], miniSaveLevel, uspmini::validSavingLevel);
#endif
  readBool(o[USP_KEY("miniCurfewOn")], miniCurfewOn);
  if (o[USP_KEY("miniCurfewStart")].is<const char*>())
    miniCurfewStartMin = hhmmToMin(o[USP_KEY("miniCurfewStart")], miniCurfewStartMin);
  if (o[USP_KEY("miniCurfewEnd")].is<const char*>())
    miniCurfewEndMin = hhmmToMin(o[USP_KEY("miniCurfewEnd")], miniCurfewEndMin);
  readRange(o[USP_KEY("miniTimeFormat")], miniTimeFormat, 0, 2);
  readRange(o[USP_KEY("miniDateFormat")], miniDateFormat, 0, 2);
#if USP_MINI_THEMES
  readValid(o[USP_KEY("miniTheme")], miniTheme, uspmini::validTheme);
#endif
  colorFromJson(o[USP_KEY("miniBackground")], miniBackground);
  readValid(o[USP_KEY("miniSecondsPosition")], miniSecondsPosition, uspmini::validSecondsPosition);
  readValid(o[USP_KEY("miniClockFace")], miniClockFace, uspmini::validClockFace);
  // Each part on its own: a missing or wrong value keeps that part's colour.
  JsonObjectConst colors=o[USP_KEY("miniClockColors")];
  for(int i=0;i<uspmini::kClockRoleCount;i++)
    colorFromJson(colors[kClockRoleKeys[i]],miniClockColors[i]);
  currencyFromJson(o[USP_KEY("miniCurrency")]);
  for(const FunctionNumber& row:kFunctionNumbers)
    readValid(o[USP_KEY_IN_FLASH(row.jsonKey)],this->*flashPart(&row.value),flashPart(&row.valid));
  const JsonObjectConst sports=o[USP_KEY("miniSports")];
  readValid(sports[USP_KEY("views")], miniSportsViews, uspmini::validSportsViews);
  readValid(sports[USP_KEY("football")], miniFootball, uspmini::validFootball);
  readValid(sports[USP_KEY("remind")], miniSportsRemind, uspmini::validSportsRemind);
#if USP_MINI_EVENTS
  const char* events=o[USP_KEY("miniEvents")].as<const char*>();
  if(uspmini::validEventList(events)&&
     !uspmini::checkedText(miniEvents,events,strlen(events)))return false;
#endif
#if USP_MINI_MEDS
  const char* meds=o[USP_KEY("miniMeds")].as<const char*>();
  if(uspmini::validMedList(meds)&&strcmp(miniMeds.c_str(),meds)!=0) {
    static uint16_t lists=0;
    if(!uspmini::checkedText(miniMeds,meds,strlen(meds)))return false;
    miniMedsList=++lists;
  }
  readBool(o[USP_KEY("miniMedsPrivate")], miniMedsPrivate);
#endif
  readValid(o[USP_KEY("miniForecastDays")], miniForecastDays, uspmini::validForecastDays);
  readBool(o[USP_KEY("miniAirOn")], miniAirOn);
  readValid(o[USP_KEY("miniWeatherLines")], miniWeatherLines, uspmini::validWeatherLines);
  readBool(o[USP_KEY("miniWeatherMotion")], miniWeatherMotion);
  // Screens shown in rotation (bits of uspmini::Page). Unknown bits are
  // dropped. A screen this build leaves
  // out stays chosen here and is skipped only while the panel runs.
  if (o[USP_KEY("miniScreens")].is<int>()) {
    const int mask=o[USP_KEY("miniScreens")].as<int>();
    // The own screens have no bit here: "miniOwn" switches them.
    if (mask>=0 && mask<=0xFFFF)
      miniScreens=(mask&uspmini::kPageMask)|(miniScreens&uspmini::kOwnPageMask);
  }
  if(!o[USP_KEY("miniScreenOrder")].isUnbound())
    uspmini::readScreenOrder(o[USP_KEY("miniScreenOrder")],miniScreenOrder);
  readRange(o[USP_KEY("miniRotateSec")], miniRotateSec, 5, 300);
#if USP_MINI_SMART_ROTATION
  if(!o[USP_KEY("miniRotation")].isUnbound())
    uspmini::readScreenPlan(o[USP_KEY("miniRotation")],miniScreenPlan);
#endif
#if USP_MINI_OWN_SCREENS
  if(uspmini::validOwnScreens(o[USP_KEY("miniOwn")])&&
     !uspmini::readOwnScreens(o[USP_KEY("miniOwn")],miniOwn,miniScreenOrder,miniScreens))return false;
#endif
  // Last: the list of names counts more than the older settings above.
  uspmini::ScreenList list;
  if(uspmini::readScreenList(o[USP_KEY("miniScreenList")].as<const char*>(),list)) {
    miniScreenOrder=list.order;
    miniScreens=list.on;
    memcpy(miniScreenPlan.seconds,list.seconds,sizeof(list.seconds));
  }
  // Checked when all screens are known: an own screen alone is enough.
  if(!builtScreens())miniScreens|=uspmini::kTimePageMask;
  readRange(o[USP_KEY("miniDotsOff")], miniDotsOff, 0, uspmini::kAllDots);
  if(!o[USP_KEY("clock2")].isUnbound())clock2FromJson(o[USP_KEY("clock2")].as<JsonObjectConst>());
#if USP_MINI_WORLD_CLOCK
  if(!o[USP_KEY("worldClocks")].isUnbound())worldClocksFromJson(o[USP_KEY("worldClocks")]);
#endif
  return true;
}

// The alert map: a whole object with values in their limits, or nothing.
bool ClockSettings::validMap(JsonObjectConst o) {
  const auto views=o[USP_KEY("views")],region=o[USP_KEY("region")],occupied=o[USP_KEY("occupied")];
  if(!views.is<int>()||!region.is<int>()||!o[USP_KEY("kinds")].is<bool>())return false;
  if(!occupied.isUnbound()&&!occupied.is<bool>())return false;
  const int id=region.as<int>();
  return uspmini::validMapViews(views.as<int>())&&
         (!id||(id>0&&id<=65535&&uspmini::validRegion(uint16_t(id))));
}
void ClockSettings::mapFromJson(JsonObjectConst o) {
  if(!validMap(o))return;
  miniMapViews=o[USP_KEY("views")].as<uint8_t>();
  miniMapKinds=o[USP_KEY("kinds")].as<bool>();
  miniMapRegion=o[USP_KEY("region")].as<uint16_t>();
  readBool(o[USP_KEY("occupied")],miniMapOccupied);
}

// Alert display and the alert region and district.
void ClockSettings::alertFromJson(JsonObjectConst o) {
  readBool(o[USP_KEY("miniAlertPriority")], miniAlertPriority);
  readBool(o[USP_KEY("miniAlertInRotation")], miniAlertInRotation);
  readBool(o[USP_KEY("miniAlerts")], miniAlertsOn);
  readRange(o[USP_KEY("miniOffAbroad")], miniOffAbroad, 0, 3);
  readBool(o[USP_KEY("miniAlertDuration")], miniAlertDuration);
  readBool(o[USP_KEY("miniAlertFrame")], miniAlertFrame);
  if (o[USP_KEY("miniAlertRegion")].is<int>()) {
    const int id=o[USP_KEY("miniAlertRegion")].as<int>();
    if(id>=0 && id<=65535 && uspmini::validRegion(uint16_t(id)) && id!=miniAlertRegion) {
      miniAlertRegion=uint16_t(id);
      // A district belongs to one region: a new region without a new
      // district means the whole region.
      if(o[USP_KEY("miniDistrict")].isUnbound()) miniDistrictKey[0]=miniDistrictName[0]=0;
    }
  }
  if(!o[USP_KEY("miniDistrict")].isUnbound())districtFromJson(o[USP_KEY("miniDistrict")].as<JsonObjectConst>());
  mapFromJson(o[USP_KEY("miniMap")].as<JsonObjectConst>());
}

// Power screen look, the schedule group, the Shelly meter and SvitloBot.
void ClockSettings::powerFromJson(JsonObjectConst o) {
  readValid(o[USP_KEY("miniPowerLayout")], miniPowerLayout, uspmini::acceptedPowerLayout);
  readBool(o[USP_KEY("miniPowerLargeCells")], miniPowerLargeCells);
  readBool(o[USP_KEY("miniPowerShowProgress")], miniPowerShowProgress);
  readBool(o[USP_KEY("miniPowerShowNote")], miniPowerShowNote);
  if(!o[USP_KEY("miniPower")].isUnbound()) {
    auto loc=o[USP_KEY("miniPower")].as<JsonObjectConst>();
    if(validPowerLocation(loc)) {
      const char* op=loc[USP_KEY("operator")];const char* group=loc[USP_KEY("group")];
      memcpy(miniPowerOperator,op,strlen(op)+1);
      memcpy(miniPowerGroup,group,strlen(group)+1);
    }
  }
  if(!o[USP_KEY("miniShelly")].isUnbound())shellyFromJson(o[USP_KEY("miniShelly")].as<JsonObjectConst>());
#if USP_MINI_POWER
  if(!o[USP_KEY("miniSvitlobot")].isUnbound())svitlobotFromJson(o[USP_KEY("miniSvitlobot")].as<JsonObjectConst>());
  const bool host=miniSvitlobotHost[0]&&miniSvitlobotMode==uint8_t(uspmini::SvitlobotMode::Host);
#else
  const bool host=false;
#endif
  // Last, because the choice depends on the devices read above.
  if(miniPowerLayout==uspmini::kRetiredStatsLayout)
    miniPowerLayout=uspmini::replacedStatsLayout(miniShellyHost[0],host);
}

// Weather place (a preset city or a searched place) and sun brightness.
void ClockSettings::weatherFromJson(JsonObjectConst o) {
  if (!o[USP_KEY("weatherLocation")].isUnbound()) {
    auto loc = o[USP_KEY("weatherLocation")].as<JsonObjectConst>();
    if (validWeatherLocation(loc)) {
      weatherCity = 255;
      weatherId = loc[USP_KEY("id")];
      auto label = loc[USP_KEY("label")].as<JsonString>();
      memcpy(weatherName, label.c_str(), label.size()+1);
      lat = loc[USP_KEY("lat")];
      lon = loc[USP_KEY("lon")];
    }
  } else if (o[USP_KEY("weatherCity")].is<int>() && uspmini::validCity(o[USP_KEY("weatherCity")].as<int>())) {
    weatherCity = o[USP_KEY("weatherCity")].as<int>();
    weatherId = 0;
    weatherName[0] = 0;
    const auto preset = uspmini::city(weatherCity);
    lat = preset.lat;
    lon = preset.lon;
  }
  readBool(o[USP_KEY("sunEnabled")], sunEnabled);
  readClamped(o[USP_KEY("sunLow")], sunLow, 0, 100);
  readClamped(o[USP_KEY("sunRise")], sunRise, 0, 120);
  readClamped(o[USP_KEY("sunSet")], sunSet, 0, 120);
  readClamped(o[USP_KEY("sunOverlap")], sunOverlap, 0, 2);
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
  auto label = loc[USP_KEY("label")].as<JsonString>();
  memcpy(weather2Name, label.c_str(), label.size()+1);
  weather2Id = loc[USP_KEY("id")];
  weather2Lat = loc[USP_KEY("lat")];
  weather2Lon = loc[USP_KEY("lon")];
}

bool ClockSettings::fromJson(JsonObjectConst o) {
  if (!textFromJson(o) || !screensFromJson(o)) return false;
  alertFromJson(o);
  powerFromJson(o);
  weatherFromJson(o);
  readClamped(o[USP_KEY("miniWeatherLayout")], miniWeatherLayout, 0, 2);
  if (!o[USP_KEY("weather2Location")].isUnbound()) weather2FromJson(o[USP_KEY("weather2Location")]);
  readBool(o[USP_KEY("miniBetaUpdates")], miniBetaUpdates);
  readBool(o[USP_KEY("miniHistory")], miniHistory);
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
  o[USP_KEY("enabled")] = pass.length() > 0;
  o[USP_KEY("user")]    = user;
  o[USP_KEY("passSet")] = pass.length() > 0;
  if (includeSecrets) o[USP_KEY("pass")] = pass;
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
  if(o[USP_KEY("user")].is<const char*>()){
    const JsonString v=o[USP_KEY("user")].as<JsonString>();
    if(!uspmini::checkedText(user,v.c_str(),v.size()))return false;
  }
  if(o[USP_KEY("removePass")]|false){
    if(!uspmini::checkedText(pass,"",0))return false;
  }
  const bool neverInForce=o[USP_KEY("enabled")].is<bool>()&&!o[USP_KEY("enabled")].as<bool>();
  if(!neverInForce&&o[USP_KEY("pass")].is<const char*>()){
    const JsonString v=o[USP_KEY("pass")].as<JsonString>();
    if(v.size()&&!uspmini::checkedText(pass,v.c_str(),v.size()))return false;
  }
  if(user.length()>=MAX_AUTH_USER_LEN)user.remove(MAX_AUTH_USER_LEN-1);
  if(pass.length()>=MAX_AUTH_PASS_LEN)pass.remove(MAX_AUTH_PASS_LEN-1);
  if(!user.length()&&!uspmini::checkedText(user,DEFAULT_AUTH_USER,strlen(DEFAULT_AUTH_USER)))return false;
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
  o[USP_KEY("colorOrder")] = (colorOrder == COLOR_ORDER_RGB) ? "rgb"
                  : (colorOrder == COLOR_ORDER_BGR) ? "bgr" : "auto";
  o[USP_KEY("invert")] = invert;
  o[USP_KEY("rGain")]  = rGain;
  o[USP_KEY("gGain")]  = gGain;
  o[USP_KEY("bGain")]  = bGain;
}

void DisplaySettings::fromJson(JsonObjectConst o) {
  if (o[USP_KEY("colorOrder")].is<const char*>()) {
    const char* c=o[USP_KEY("colorOrder")];
    colorOrder=!strcasecmp(c,"rgb")?COLOR_ORDER_RGB:
               !strcasecmp(c,"bgr")?COLOR_ORDER_BGR:COLOR_ORDER_AUTO;
  }
  if (o[USP_KEY("invert")].is<bool>()) invert = o[USP_KEY("invert")];
  if (o[USP_KEY("rGain")].is<int>()) rGain = constrain((int)o[USP_KEY("rGain")], MIN_COLOR_GAIN, MAX_COLOR_GAIN);
  if (o[USP_KEY("gGain")].is<int>()) gGain = constrain((int)o[USP_KEY("gGain")], MIN_COLOR_GAIN, MAX_COLOR_GAIN);
  if (o[USP_KEY("bGain")].is<int>()) bGain = constrain((int)o[USP_KEY("bGain")], MIN_COLOR_GAIN, MAX_COLOR_GAIN);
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
#if USP_MINI_MQTT
  mqtt.setDefaults();
#endif
#if USP_MINI_AIDA64
  aida64 = {};
#endif
  hub[0] = 0;
#if USP_MINI_ALERT_RELAY
  alertRelay.clear();
#endif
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
  Serial.println(F("[settings] first install: formatting the filesystem"));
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
  Serial.println(F("[settings] first install: formatting the filesystem"));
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
  if(!f||f.print("USP Mini\n")==0)Serial.println(F("[settings] marker not saved"));
  f.close();
}

static bool saveSettingsImpl(const Settings& s, bool keep);

// First install: save the factory defaults (open setup hotspot) so the next
// boot finds a normal settings file. The home Wi-Fi is taken over when a
// loader left it in the chip; without it, or when joining it fails, the setup
// hotspot opens.
static bool saveFirstInstallDefaults(Settings& s) {
  g_firstInstall=false;
  if(chipwifi::read(s.wifi[0]))s.wifiCount=1;
  if(saveSettingsImpl(s,/*keep=*/false)){
    uspmini::saveNews(LittleFS,FW_VERSION,uspmini::News::None);   // new, not updated
    chipwifi::forget();
    return true;
  }
  s.integrityFailed=s.apBlocked=true;
  return false;
}

// Devices set up before 0.4.0 got the default network name "smalltv-XXXX"
// (XXXX from the chip number). That old default is replaced by the new one;
// a name the user chose is kept. This is only cosmetic, so a failure is
// never fatal: an empty name makes the network code use the default anyway.
static void upgradeOldHostname(Settings& s) {
  char old[16];
  USP_SNPRINTF(old,sizeof(old),"smalltv-%lx",static_cast<unsigned long>(platformChipId()&0xffff));
  if(s.hostname!=old&&s.hostname!="smalltv")return;
  if(!uspmini::checkedText(s.hostname,DEFAULT_HOSTNAME,strlen(DEFAULT_HOSTNAME)))
    Serial.println(F("[settings] network name not renamed"));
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
  const auto auth=doc[USP_KEY("auth")].as<JsonObjectConst>();
  if((!doc[USP_KEY("auth")].isUnbound()&&auth.isNull())||
     ((auth[USP_KEY("enabled")]|false)&&!s.auth.pass.length())||
     ((auth[USP_KEY("passSet")]|false)&&!(auth[USP_KEY("enabled")].is<bool>()&&!auth[USP_KEY("enabled")].as<bool>())&&!s.auth.pass.length()))
    s.integrityFailed=true;
  if(s.integrityFailed){s.apBlocked=true;return false;}

  // Independent of String allocation, legacy invalid input stays blocked.
  if(!doc[USP_KEY("apPass")].isUnbound()&&!settingsValidApPassword(doc[USP_KEY("apPass")]))
    s.apBlocked=true;

  const char* previousMode=doc[USP_KEY("mode")] | "";
  if (strcmp(previousMode,"mini")) {
    if(!uspmini::checkedText(s.clock.lang,"uk",2))s.integrityFailed=true;
    if (!s.clock.tz.length() || s.clock.tzPosix=="UTC0") {
      if(!uspmini::checkedText(s.clock.tz,DEFAULT_TZ_NAME,strlen(DEFAULT_TZ_NAME))||
         !uspmini::checkedText(s.clock.tzPosix,DEFAULT_TZ_POSIX,strlen(DEFAULT_TZ_POSIX)))
        s.integrityFailed=true;
    }
    if(s.integrityFailed){s.apBlocked=true;return false;}
  }
  // No JSON views are used after this point. Release the parsed document
  // before LittleFS opens the initialization marker.
  doc.clear();
  writeMarker();   // protect this volume from the first-install format
  // A loader used on a panel that is already set up leaves its copy as well.
  chipwifi::forget();
  return true;
}

#if defined(USP_CUSTOM_BUILD)
// An own build (docs/CUSTOM_BUILD.md) may lack any feature. Its settings
// stay in the file, so a later build with that feature finds them again.
// The ready-made builds have none of this code.

// Copies one setting, if there is one.
template <class Key>
static void copyKey(JsonObjectConst from, JsonObject to, Key key) {
  if (!from[key].isUnbound()) to[key] = from[key];
}

// The group of settings `key`, made when there is none yet.
template <class Key>
static JsonObject groupOf(JsonObject root, Key key) {
  return root[key].template is<JsonObject>() ? root[key].template as<JsonObject>()
                                            : root[key].template to<JsonObject>();
}

// Copies the settings that only a left out feature writes. A new setting
// inside "#if USP_MINI_..." belongs here too: tests/test_settings_kept.py.
static void copyLeftOut(JsonObjectConst from, JsonObject to) {
  if (!USP_MINI_AIDA64) copyKey(from, to, USP_KEY("aida64"));
  if (!USP_MINI_ALERT_RELAY) copyKey(from, to, USP_KEY("alertRelay"));
  if (!USP_MINI_MQTT) {
    copyKey(from, to, USP_KEY("mqtt"));
  } else if (!USP_MINI_MQTT_WIDGETS) {
    JsonObjectConst stored = from[USP_KEY("mqtt")];
    JsonObject mqtt = groupOf(to, USP_KEY("mqtt"));
    copyKey(stored, mqtt, USP_KEY("widgetTopic"));
    copyKey(stored, mqtt, USP_KEY("commands"));
  }
  JsonObjectConst stored = from[USP_KEY("clock")];
  JsonObject clock = groupOf(to, USP_KEY("clock"));
  if (!USP_MINI_POWER) copyKey(stored, clock, USP_KEY("miniSvitlobot"));
  if (!USP_MINI_WORLD_CLOCK) copyKey(stored, clock, USP_KEY("worldClocks"));
  if (!USP_MINI_SMART_ROTATION) copyKey(stored, clock, USP_KEY("miniRotation"));
  if (!USP_MINI_OWN_SCREENS) copyKey(stored, clock, USP_KEY("miniOwn"));
  if (!USP_MINI_THEMES) copyKey(stored, clock, USP_KEY("miniTheme"));
  if (!USP_MINI_EVENTS) copyKey(stored, clock, USP_KEY("miniEvents"));
  if (!USP_MINI_MEDS) {
    copyKey(stored, clock, USP_KEY("miniMeds"));
    copyKey(stored, clock, USP_KEY("miniMedsPrivate"));
  }
  if (!USP_MINI_SAVING) {
    copyKey(stored, clock, USP_KEY("miniSaveNight"));
    copyKey(stored, clock, USP_KEY("miniSaveBattery"));
    copyKey(stored, clock, USP_KEY("miniSaveLevel"));
  }
}

// Reads the settings of left out features from the file into `kept`. The
// rest of the file is gone from memory before the new one is put together.
// False when the file cannot be read to its end, or the memory is too short:
// then nothing may be saved, or the settings in the file would be lost. The
// panel started with this file, so it is there and whole: a damaged one
// blocks every save but the factory reset (settingsUsable()).
static bool readLeftOut(JsonDocument& kept) {
  File file = LittleFS.open(CONFIG_PATH, "r");
  if (!file) return false;
  JsonDocument stored;
  const DeserializationError error = deserializeJson(stored, file);
  file.close();
  if (error || !stored.is<JsonObject>()) return false;
  copyLeftOut(stored.as<JsonObjectConst>(), kept.to<JsonObject>());
  return !kept.overflowed();
}
#endif

// Writes the settings file. `keep`: an own build also keeps the settings of
// features it does not have. Not at the first start, when there is no file,
// and not at a factory reset, which erases them.
static bool saveSettingsImpl(const Settings& s, bool keep) {
  if(!uspmini::settingsUsable(s))return false;
#if defined(USP_CUSTOM_BUILD)
  JsonDocument kept;
  if(keep&&!readLeftOut(kept))return false;
#else
  (void)keep;
#endif
  JsonDocument doc;
  JsonObject root = doc.to<JsonObject>();
  settingsToJson(s, root, /*includeSecrets=*/true);
#if defined(USP_CUSTOM_BUILD)
  copyLeftOut(kept.as<JsonObjectConst>(), root);
#endif

  // Never truncate the working settings when a full disk or interrupted
  // save prevents writing the replacement.
  if (!saveJsonAtomicallyVerified(LittleFS,doc,CONFIG_PATH,TMP_PATH))return false;
  // The verified rename is complete; the marker needs no JSON data.
  doc.clear();
  writeMarker();
  return true;
}

bool saveSettings(const Settings& s){
  return saveSettingsImpl(s,/*keep=*/true);
}
static bool factoryResetImpl(Settings& s) {
  if(!settingsMounted())return false;
  return uspmini::factoryResetAtomically(
      s,[](const Settings& empty){return saveSettingsImpl(empty,/*keep=*/false);});
}

bool factoryReset(Settings& s){
  return factoryResetImpl(s);
}


// ---------------------------------------------------------------------------
void settingsToJson(const Settings& s, JsonObject root, bool includeSecrets) {
  root[USP_KEY("hostname")]   = s.hostname;

  // WiFi networks. Passwords only reach the config file, never the web API.
  JsonArray wf = root[USP_KEY("wifi")].to<JsonArray>();
  for (uint8_t i = 0; i < s.wifiCount; i++) {
    JsonObject e = wf.add<JsonObject>();
    e[USP_KEY("ssid")]    = s.wifi[i].ssid;
    e[USP_KEY("passSet")] = s.wifi[i].pass.length() > 0;
    if (includeSecrets) e[USP_KEY("pass")] = s.wifi[i].pass;
  }
  // Legacy mirror of the primary network, kept for one release so a firmware
  // downgrade still finds its WiFi in config.json.
  if(s.wifiCount)root[USP_KEY("staSsid")]=s.wifi[0].ssid;
  else root[USP_KEY("staSsid")]="";
  root[USP_KEY("staPassSet")] = s.wifiCount && s.wifi[0].pass.length() > 0;
  root[USP_KEY("apSsid")]     = s.apSsid;
  root[USP_KEY("apPassSet")]  = s.apBlocked || s.apPass.length() > 0;
  if (includeSecrets) {
    if(s.wifiCount)root[USP_KEY("staPass")]=s.wifi[0].pass;
    else root[USP_KEY("staPass")]="";
    root[USP_KEY("apPass")]   = s.apPass;
  }

  // Mode + shared HTTP/display
  root[USP_KEY("mode")] = "mini";
  root[USP_KEY("brightness")]        = s.brightness;
  root[USP_KEY("autoBrightness")]    = s.autoBrightness;
  root[USP_KEY("backlightInverted")] = s.backlightInverted;
  root[USP_KEY("rotation")]          = s.rotation;

  // Feature slices
  s.clock.toJson(root[USP_KEY("clock")].to<JsonObject>(), includeSecrets);
  s.display.toJson(root[USP_KEY("display")].to<JsonObject>());
  s.auth.toJson(root[USP_KEY("auth")].to<JsonObject>(), includeSecrets);
#if USP_MINI_MQTT
  s.mqtt.toJson(root[USP_KEY("mqtt")].to<JsonObject>(), includeSecrets);
#endif
#if USP_MINI_AIDA64
  auto aida = root[USP_KEY("aida64")].to<JsonObject>();
  aida[USP_KEY("enabled")] = s.aida64.enabled;
  aida[USP_KEY("inRotation")] = s.aida64.inRotation;
  aida[USP_KEY("priority")] = s.aida64.priority;
  aida[USP_KEY("largeTemperature")] = s.aida64.largeTemperature;
  aida[USP_KEY("host")] = s.aida64.host;
  aida[USP_KEY("port")] = s.aida64.port;
  auto limits = aida[USP_KEY("limits")].to<JsonObject>();
  for (unsigned kind = 0; kind < uspmini::kAidaLimitCount; ++kind) {
    auto pair = limits[aidaLimitKey(kind)].to<JsonArray>();
    pair.add(s.aida64.limits.warn[kind]);
    pair.add(s.aida64.limits.high[kind]);
  }
#endif
  root[USP_KEY("hub")] = static_cast<const char*>(s.hub);
#if USP_MINI_ALERT_RELAY
  s.alertRelay.toJson(root[USP_KEY("alertRelay")].to<JsonObject>(), includeSecrets);
#endif
}

#if USP_MINI_AIDA64
// Read the colour limits {"load":[70,90],"cpu":[..],"gpu":[..],"drive":[..]}
// into `out`. A kind that is not given keeps its limits; false when a
// given pair is not two whole numbers with 1 <= yellow < red <= the largest.
static bool applyAidaLimits(JsonVariantConst value, uspmini::Aida64Limits& out) {
  if (value.isUnbound()) return true;
  if (!value.is<JsonObjectConst>()) return false;
  for (unsigned kind = 0; kind < uspmini::kAidaLimitCount; ++kind) {
    const JsonVariantConst pair = value[aidaLimitKey(kind)];
    if (pair.isUnbound()) continue;
    const auto list = pair.as<JsonArrayConst>();
    if (list.size() != 2 || !list[0].is<uint8_t>() || !list[1].is<uint8_t>()) return false;
    const uint8_t warn = list[0], high = list[1];
    if (!uspmini::aidaLimitsValid(kind, warn, high)) return false;
    out.warn[kind] = warn;
    out.high[kind] = high;
  }
  return true;
}

// Validate the resulting endpoint before committing any part of the update.
bool Aida64Settings::apply(JsonVariantConst value) {
  if (value.isUnbound()) return true;
  if (!value.is<JsonObjectConst>()) return false;
  Aida64Settings next = *this;
  const auto rotation = value[USP_KEY("inRotation")];
  if (!rotation.isUnbound()) {
    if (!rotation.is<bool>()) return false;
    next.inRotation = rotation.as<bool>();
  }
  const auto stay = value[USP_KEY("priority")];
  if (!stay.isUnbound()) {
    if (!stay.is<bool>()) return false;
    next.priority = stay.as<bool>();
  }
  const auto large = value[USP_KEY("largeTemperature")];
  if (!large.isUnbound()) {
    if (!large.is<bool>()) return false;
    next.largeTemperature = large.as<bool>();
  }
  const auto on = value[USP_KEY("enabled")];
  const auto ip = value[USP_KEY("host")];
  const auto number = value[USP_KEY("port")];
  if (!on.isUnbound()) {
    if (!on.is<bool>()) return false;
    next.enabled = on.as<bool>();
  }
  if (!ip.isUnbound()) {
    if (!ip.is<const char*>()) return false;
    const auto str = ip.as<JsonString>();
    const char* p = str.c_str();
    if (str.size() >= sizeof(host) || strlen(p) != str.size()) return false;
    if (*p) {
      if (!uspmini::validShellyHost(p)) return false;
      const int first = atoi(p);
      if (!first || first == 127 || first >= 224) return false;
      for (const char* q = p; *q; ++q)
        if ((q == p || q[-1] == '.') && *q == '0' && isdigit(q[1])) return false;
    }
    memcpy(next.host, p, str.size() + 1);
  }
  if (!number.isUnbound()) {
    if (!number.is<uint16_t>() || !number.as<uint16_t>()) return false;
    next.port = number.as<uint16_t>();
  }
  if (next.enabled && !next.host[0]) return false;
  if (!applyAidaLimits(value[USP_KEY("limits")], next.limits)) return false;
  *this = next;
  return true;
}
#endif

// Apply only the keys that are present (partial update friendly). Accepts both
// the nested layout and the legacy flat layout (feature keys at the top level).
bool settingsValidApPassword(JsonVariantConst value) {
  if(!value.is<const char*>())return false;
  const JsonString text=value.as<JsonString>();
  return uspmini::validApPassword(text.c_str(),text.size());
}

// Every screen the owner had switched on, a bit for each by its number in
// uspmini::Page. Screens this build leaves out do not count: the page of
// 0.6.1 and 0.6.2 had no check box for their dots.
static uint32_t dotsScreens(const Settings& s) {
  const ClockSettings& c = s.clock;
  uspmini::ScreenMask screens = c.builtScreens();
  if (!USP_MINI_SHELLY) screens &= ~uspmini::kVoltagePageMask;
  if (!USP_MINI_POWER) screens &= ~uspmini::kPowerPageMask;
  screens = uspmini::weatherRotationMask(uspmini::visibleScreens(screens), c.miniWeatherLayout);
#if USP_MINI_AIDA64
  if (s.aida64.enabled && (s.aida64.inRotation || s.aida64.priority)) screens |= 1u << 2;
#endif
  return screens;
}
// 0.6.1 and 0.6.2 kept the screens without status dots ("miniDotsHidden")
// and not the dots. Read after all the screens are known.
static void oldDotsFromJson(Settings& s, JsonObjectConst clock) {
  const JsonVariantConst hidden = clock[USP_KEY("miniDotsHidden")];
  if (clock[USP_KEY("miniDotsOff")].isUnbound() && hidden.is<uint32_t>())
    s.clock.miniDotsOff = uspmini::dotsOffFromScreens(hidden.as<uint32_t>(), dotsScreens(s));
}

void settingsApplyJson(Settings& s, JsonObjectConst root) {
  if(s.integrityFailed)return;
  if(!uspmini::optionalText(root[USP_KEY("hostname")])||!uspmini::optionalText(root[USP_KEY("apSsid")])||
     (!root[USP_KEY("hostname")].isUnbound()&&!uspmini::jsonText(s.hostname,root[USP_KEY("hostname")]))||
     !uspmini::applyWifiSettings(s,root)||
     (!root[USP_KEY("apSsid")].isUnbound()&&!uspmini::jsonText(s.apSsid,root[USP_KEY("apSsid")]))){
    s.integrityFailed=true;return;
  }
  if(s.apSsid=="SmallTV-Setup"||!s.apSsid.length())
    if(!uspmini::checkedText(s.apSsid,DEFAULT_AP_SSID,strlen(DEFAULT_AP_SSID))){
      s.integrityFailed=true;return;
    }
  // Invalid submissions never replace an existing credential.
  if(settingsValidApPassword(root[USP_KEY("apPass")])){
    const JsonString pass=root[USP_KEY("apPass")].as<JsonString>();
    uspmini::assignApCredential(s,pass.c_str(),pass.size());
  }

  s.mode = MODE_MINI;

  if (root[USP_KEY("brightness")].is<int>())         s.brightness = constrain((int)root[USP_KEY("brightness")], 0, 100);
  if (root[USP_KEY("autoBrightness")].is<bool>())    s.autoBrightness = root[USP_KEY("autoBrightness")];
  if (root[USP_KEY("backlightInverted")].is<bool>()) s.backlightInverted = root[USP_KEY("backlightInverted")];
  if (root[USP_KEY("rotation")].is<int>())           s.rotation = (uint8_t)(((int)root[USP_KEY("rotation")]) & 3);

  // Nested settings objects; each is applied only when present.
  if(!root[USP_KEY("clock")].isUnbound()&&
     (!root[USP_KEY("clock")].is<JsonObjectConst>()||!s.clock.fromJson(root[USP_KEY("clock")].as<JsonObjectConst>())))
    s.integrityFailed=true;
  if (root[USP_KEY("display")].is<JsonObjectConst>()) s.display.fromJson(root[USP_KEY("display")].as<JsonObjectConst>());
  if(!root[USP_KEY("auth")].isUnbound()&&
     (!root[USP_KEY("auth")].is<JsonObjectConst>()||!s.auth.fromJson(root[USP_KEY("auth")].as<JsonObjectConst>())))
    s.integrityFailed=true;
#if USP_MINI_MQTT
  // A wrong "mqtt" object is refused by the web page check before this;
  // in a stored file it is left out, so a broken MQTT setting never stops
  // the panel from starting.
  if (root[USP_KEY("mqtt")].is<JsonObjectConst>()) s.mqtt.fromJson(root[USP_KEY("mqtt")].as<JsonObjectConst>());
#endif

#if USP_MINI_AIDA64
  s.aida64.apply(root[USP_KEY("aida64")]);
#endif
  if (const auto hub = root[USP_KEY("hub")]; uspmini::fitsChecked(s.hub, hub, uspmini::validHub))
    uspmini::copyText(s.hub, hub);
#if USP_MINI_ALERT_RELAY
  s.alertRelay.apply(root[USP_KEY("alertRelay")]);
#endif
  oldDotsFromJson(s, root[USP_KEY("clock")]);

  // The sun schedule and the light sensor each pick the brightness alone: not
  // both. Whichever this save turned on wins; if both arrive on (or both were
  // already stored), the sun schedule wins.
  if (s.autoBrightness && s.clock.sunEnabled) {
    JsonObjectConst c = root[USP_KEY("clock")].as<JsonObjectConst>();
    bool autoNew = root[USP_KEY("autoBrightness")].is<bool>() && root[USP_KEY("autoBrightness")].as<bool>();
    bool sunNew = c[USP_KEY("sunEnabled")].is<bool>() && c[USP_KEY("sunEnabled")].as<bool>();
    if (autoNew && !sunNew) s.clock.sunEnabled = false;
    else s.autoBrightness = false;
  }
}
