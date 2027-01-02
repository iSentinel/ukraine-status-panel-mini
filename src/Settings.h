// Settings.h — persisted configuration (LittleFS /config.json)
//
// Device and network fields live at the top level of config.json; the clock,
// weather, alert and power settings are in "clock", the panel colours in
// "display" and the web password in "auth".
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include "config.h"
#ifndef USP_MINI_AIDA64
#define USP_MINI_AIDA64 0
#endif
#include "MiniRegionalEvidence.h"   // district sizes
#include "MiniSvitlobot.h"          // SvitloBot key size
#include "MiniClockLook.h"          // clock screen colours and seconds place
#include "MiniCurrency.h"           // currency screen choices
#include "MiniFuel.h"               // fuel screen choices
#include "MiniSportsTables.h"       // sports screen choices
#include "MiniOwnScreen.h"
#include "MiniRotation.h"           // the type of the screen order
#include "MiniMapViews.h"           // views of the alert map screen
#include "MiniFlipClock.h"          // look of the large clock
#include "MiniWorldClock.h"         // clocks of other cities
#include "MiniMqttSettings.h"       // MQTT / Home Assistant settings
#include "MiniHub.h"
#include "MiniRelaySettings.h"      // the owner's own alert server
#include "MiniSaving.h"             // energy saving choices
#include "MiniAida64Limits.h"       // colour limits of the PC screen

// One saved WiFi station network. The device keeps up to MAX_WIFI_NETS and
// joins the strongest visible one at boot (hidden SSIDs are tried last).
struct WifiCred {
  String ssid;
  String pass;
};

// miniBackground value for "the usual dark background".
constexpr uint32_t kDefaultBackground = 0xFFFFFFFF;
static_assert(kDefaultBackground == uspmini::kNoOwnColor,
              "Both mean: no own colour (saved as \"\")");

// ---- Clock / night mode slice (device-wide) --------------------------------
struct ClockSettings {
  String   tz;            // IANA display name, e.g. "Europe/Rome" (UI round-trip)
  String   tzPosix;       // POSIX TZ rule the device feeds SNTP
  String   lang;          // screen language: "uk", "ru" or "en"
  bool     nightEnabled;  // dim/blank on a nightly schedule
  uint16_t nightStartMin; // minutes since local midnight (0..1439)
  uint16_t nightEndMin;
  uint8_t  nightLevel;    // 0..100, 0 = backlight off
  // Energy saving (MiniSaving.h): in the hours of the night mode, and while
  // the charge of the UPS is below miniSaveBattery percent (0: never), then
  // with a backlight of at most miniSaveLevel percent.
  bool     miniSaveNight;
  uint8_t  miniSaveBattery,miniSaveLevel;
  // Curfew note in the quiet footer (MiniCurfew.h). JSON: "miniCurfewOn",
  // "miniCurfewStart" and "miniCurfewEnd" ("HH:MM", local time).
  bool     miniCurfewOn;
  uint16_t miniCurfewStartMin; // minutes since local midnight (0..1439)
  uint16_t miniCurfewEndMin;
  // Location (0,0 = not set), used by the weather and the sun schedule.
  float    lat, lon;
  uint8_t weatherCity;  // 255 selects a custom forecast location.
  uint32_t weatherId;
  char weatherName[65];
  static bool validWeatherLocation(JsonObjectConst location);
  // Second weather place, shown on its own weather screen (Page::Weather2).
  // An empty name means that no second place is set. JSON:
  // "weather2Location", the same object as "weatherLocation" ({id, label,
  // lat, lon}), or null to remove the place. Only the weather uses it: the
  // sun, the time zone and the alerts follow the main place.
  float    weather2Lat, weather2Lon;
  uint32_t weather2Id;
  char weather2Name[65];
  static bool validWeather2Location(JsonVariantConst location);
  uint8_t miniWeatherLayout; // 0 separate, 1 compact pair, 2 main + summary
  // Screens in the rotation: bits of uspmini::Page (1 clock, 2 weather,
  // 8 power, 65536 the first own screen). JSON: "miniScreenList" and the
  // older settings (MiniScreenOrder.h).
  uspmini::ScreenMask miniScreens;
  uint16_t miniRotateSec;
  uspmini::ScreenOrder miniScreenOrder;  // places of all screens, also of the ones that are off
  // Own time of each screen, the pinned screen and the events that show a
  // screen. JSON: "miniRotation" (MiniScreenPlan.h).
  uspmini::ScreenPlan miniScreenPlan;
#if USP_MINI_OWN_SCREENS
  // Screens the owner builds. JSON: "miniOwn" (MiniOwnScreen.h).
  uspmini::OwnScreen miniOwn[uspmini::kOwnScreens];
#endif
  /** The screens that are on, without own screens that are not built yet. */
  uspmini::ScreenMask builtScreens() const;
  /** True when a screen in the rotation has rows of a kind `first`..`last`. */
  bool ownNeeds(char first,char last) const;
  /** True when some screen shows the values from the home server. */
  bool wantsHomeValues() const;
  bool miniAlertPriority;
  bool miniAlertInRotation; // full-screen alert as one more rotation screen
                            // (only while an alert is on and priority is off)
  bool miniAlertsOn;      // false: no alert fetch, no alert line or colour (e.g. abroad)
  uint8_t miniOffAbroad;  // what the web page switched off for a place abroad:
                          // bit 1 alerts, bit 2 power screen (so it can switch them back on)
  uint16_t miniAlertRegion;
  // One district of the alert region (NEPTUN only): its key, as the alert
  // list writes it ("" = the whole region), and its name for the screen.
  char miniDistrictKey[uspmini::kDistrictKeySize];
  char miniDistrictName[uspmini::kDistrictNameSize];
  bool validDistrict(JsonObjectConst o) const;   // what districtFromJson() takes
  bool districtFromJson(JsonObjectConst o);
  // Alert map screen (MiniMapViews.h). JSON: "miniMap", {"views": 1..3
  // (1 Ukraine, 2 one region), "kinds": signs of the threats,
  // "region": region id to enlarge, 0 = the alert region, "occupied": the
  // occupied territory is marked; may be missing, then it stays as it was}.
  // Nothing here ever changes the panel's own alert.
  uint8_t miniMapViews;
  bool miniMapKinds;
  bool miniMapOccupied;
  uint16_t miniMapRegion;
  static bool validMap(JsonObjectConst o);       // what mapFromJson() takes
  void mapFromJson(JsonObjectConst o);
  uint8_t miniTimeFormat,miniDateFormat;
  bool miniAlertDuration;
  bool miniAlertFrame;    // true: an alert colours only a frame round the screen edges
  uint8_t miniTheme;      // colours of the screens: uspmini::Theme (0 = usual)
  // Status dots that no screen shows (MiniStatusDots.h): bit 0 Wi-Fi,
  // 1 alerts, 2 weather, 3 outage schedule, 4 Shelly. 0: all are shown.
  uint8_t miniDotsOff;
  // Background of the screens (except a full-screen alert), 0xRRGGBB, or
  // kDefaultBackground (the usual dark one). JSON: "#rrggbb" or "".
  uint32_t miniBackground;
  // Where the compact seconds go: uspmini::SecondsPosition (0..2).
  uint8_t miniSecondsPosition;
  uint8_t miniClockFace;   // look of the large clock: uspmini::ClockFace (0 = usual)
  // Own colours of the clock screen parts, by uspmini::ClockRole: 0xRRGGBB,
  // or uspmini::kNoOwnColor (the usual colour). JSON: "miniClockColors",
  // {"digits": "#rrggbb" or "", ...}.
  uint32_t miniClockColors[uspmini::kClockRoleCount];
  // Currency screen (shown when bit 32 of miniScreens is on). JSON:
  // "miniCurrency": {"source": 0..2 (uspmini::CurrencySource),
  //                  "list": 1..7 (bits: 1 USD, 2 EUR, 4 PLN)}.
  uint8_t miniCurrencySource;
  uint8_t miniCurrencyList;
  uint32_t miniCoinList;  // miniCurrency.crypto: persistent catalog bits, up to three
  static bool validCurrency(JsonVariantConst v);
  bool currencyFromJson(JsonVariantConst v);
  /** The refusal (a text in flash) for a save with a wrong number of one of
   *  the functions in kFunctionNumbers (Settings.cpp), nullptr: all is well. */
  static const char* refusedFunctionNumber(JsonObjectConst o);
  // Fuel screen (shown when bit 512 of miniScreens is on). JSON: "miniFuel",
  // the chosen chains as bits in the order of uspmini::kFuelChainList
  // (1 WOG, 2 OKKO, 4 KLO, 8 BVS, 16 Marshal, 32 Autotrans, 64 the average
  // of Ukraine), one to four.
  uint8_t miniFuelList;
  // Sports screen (shown when bit 4096 of miniScreens is on). JSON:
  // "miniSports": {"views": 1..127 (bits of uspmini::SportsView),
  //                "football": 0..5 (uspmini::Football),
  //                "remind": 0, 15, 30 or 60 minutes before a race or match}.
  uint8_t miniSportsViews;
  uint8_t miniFootball;
  uint8_t miniSportsRemind;
  // The owner's events and reminders (MiniEvents.h). JSON: "miniEvents",
  // the list as text. Takes no memory while it is empty.
  String miniEvents;
  // The owner's medicines (MiniMeds.h). JSON: "miniMeds", the list as text.
  // Takes no memory while it is empty.
  String miniMeds;
  uint16_t miniMedsList = 0;   // not saved: another number with every changed list
  bool miniMedsPrivate;   // the screen shows no names and doses of them
  uint8_t miniForecastDays;
  bool miniAirOn;         // air quality line on the weather screen (MiniAir.h)
  // Lines shown on the weather screen: bits uspmini::kWeatherFeels,
  // kWeatherHumidity, kWeatherWind, kWeatherIce (MiniCities.h). JSON:
  // "miniWeatherLines", 0..15; all on by default.
  uint8_t miniWeatherLines;
  bool miniWeatherMotion; // the weather picture moves (MiniWeatherMotion.h)
  bool miniBetaUpdates;   // look for test versions too (MiniUpdateCheck.h)
  bool miniHistory;       // keep the history of events in flash (MiniEventLog.h)
  char miniPowerOperator[41],miniPowerGroup[13];
  uint8_t miniPowerLayout;   // look of the Power screen: uspmini::PowerLayout (0..4)
  bool miniPowerLargeCells;  // Grid layout: larger hour cells, no progress bar
  bool miniPowerShowProgress; // large cells: keep the progress bar in the card
  bool miniPowerShowNote;     // large cells: keep the note "plan, not live"
  static bool validPowerLocation(JsonObjectConst loc);
  // Shelly meter for the voltage screen (MiniShelly.h). An empty host
  // switches the screen off.
  char miniShellyHost[16];   // IPv4 address, e.g. "192.168.1.50"
  uint8_t miniShellyType;    // uspmini::ShellyType
  uint8_t miniShellyPhase;   // 0..2 = A..C (Pro 3EM only)
  static bool validShelly(JsonObjectConst o);    // what shellyFromJson() takes
  bool shellyFromJson(JsonObjectConst o);
#if USP_MINI_POWER
  // SvitloBot power reports (MiniSvitlobot.h). The key is a secret: like the
  // passwords it reaches the config file and the settings export, never the
  // web API (that only says whether a key is stored).
  uint8_t miniSvitlobotMode;      // uspmini::SvitlobotMode (0 = off)
  char miniSvitlobotKey[uspmini::kSvitlobotKeySize];  // channel key from @SvitloUkraineBot, "" = none
  uint16_t miniSvitlobotOffSec;   // seconds without mains before "no power"
  char miniSvitlobotHost[16];     // IPv4 address of the device to ping (Host mode)
  static bool validSvitlobot(JsonObjectConst o); // what svitlobotFromJson() takes
  bool svitlobotFromJson(JsonObjectConst o);
#endif  // USP_MINI_POWER
  // Second clock on the clock screen. An empty clock2Posix turns it off.
  char clock2Tz[41];      // IANA name, e.g. "Asia/Shanghai" (only for the web page)
  char clock2Posix[49];   // POSIX TZ rule used to compute the time, e.g. "CST-8"
  char clock2Label[37];   // city name shown on the screen, UTF-8, e.g. "ПЕКІН"
  bool validClock2(JsonObjectConst o) const;     // what clock2FromJson() takes
  bool clock2FromJson(JsonObjectConst o);
#if USP_MINI_WORLD_CLOCK
  // World clock screen (shown when bit 2048 of miniScreens is on). JSON:
  // "worldClocks", a list of up to four objects like "clock2" ({"tz",
  // "tzPosix", "label"}). Clocks not in the list are off.
  uspmini::ZoneClock worldClocks[uspmini::kWorldClocks];
  bool validWorldClocks(JsonVariantConst v) const;  // what worldClocksFromJson() takes
  bool worldClocksFromJson(JsonVariantConst v);
#endif
  // Brightness that follows sunrise and sunset (see SunTimes.h)
  bool     sunEnabled;
  uint8_t  sunLow;        // 0..100 %, brightness at night (0 = off)
  uint8_t  sunRise;       // sunrise fade, 0..120 minutes
  uint8_t  sunSet;        // sunset fade, 0..120 minutes
  uint8_t  sunOverlap;    // with night mode: 0 night first, 1 sun first, 2 darker

  bool setDefaults();
  // includeSecrets: also write the SvitloBot key (config file, not web API).
  void toJson(JsonObject o, bool includeSecrets) const;
  bool fromJson(JsonObjectConst o);
  /** True when every text (String) here is the same as in `other`. */
  bool sameTexts(const ClockSettings& other) const;
  // The parts of fromJson(), one group of settings each.
  bool textFromJson(JsonObjectConst o);
  bool screensFromJson(JsonObjectConst o);
  void alertFromJson(JsonObjectConst o);
  void powerFromJson(JsonObjectConst o);
  void weatherFromJson(JsonObjectConst o);
  void weather2FromJson(JsonVariantConst location);
};

// ---- Web UI password slice (device-wide) -----------------------------------
// Off by default: the settings page is open on the LAN, as it always was.
// A stored password is what locks it: every page and every API endpoint is then
// behind HTTP digest auth, with the exceptions listed in WebPortal.cpp. There is
// no separate on/off switch. Like the other secrets here, the password reaches
// the config file and the settings export, never the web API.
struct AuthSettings {
  String user;
  String pass;

  bool setDefaults();
  void toJson(JsonObject o, bool includeSecrets) const;
  bool fromJson(JsonObjectConst o);
};

// ---- Panel colour slice (device-wide) --------------------------------------
// Same firmware, different panels: the SmallTV variants and even units of one
// variant render the same RGB565 value differently, and a few have red and blue
// swapped in the controller. These settings correct that per device.
struct DisplaySettings {
  uint8_t colorOrder;   // COLOR_ORDER_AUTO / _RGB / _BGR (auto = board default)
  bool    invert;       // flip the panel's inversion bit (washed-out / negative panels)
  uint8_t rGain;        // per-channel gain in percent, 50..150, 100 = untouched
  uint8_t gGain;
  uint8_t bGain;

  void setDefaults();
  void toJson(JsonObject o) const;
  void fromJson(JsonObjectConst o);
};

// ---- Physical button slice (device-wide) -----------------------------------
// Only acted on where BTN_PIN exists, but the fields persist everywhere so a
// config export/import round-trips across boards. sensitivity is the touch press
// threshold as a percent of the idle baseline; shortAction/longAction are BTN_ACT_*.
// ---- Top-level settings ----------------------------------------------------
#if USP_MINI_AIDA64
struct Aida64Settings {
  bool enabled = false;
  bool inRotation = true;
  bool priority = false;   // the PC screen stays while readings are fresh
  bool largeTemperature = false;   // cards: temperature in large digits, load small
  char host[16] = {};
  uint16_t port = 8080;
  uspmini::Aida64Limits limits;   // yellow and red levels of the PC screen
  bool apply(JsonVariantConst value);
};
#endif

struct Settings {
  // --- WiFi station networks (the device joins one of these) ---
  WifiCred wifi[MAX_WIFI_NETS];
  uint8_t  wifiCount;

  // --- Access point (config / fallback hotspot) ---
  String apSsid;
  String apPass;        // empty => open network
  bool integrityFailed=false; // unverified persisted configuration
  bool apBlocked=false; // volatile policy state, never serialized as a credential
  String hostname;      // mDNS name => http://<hostname>.local

  uint8_t mode;         // always MODE_MINI, kept for older settings files

  // --- Display ---
  uint8_t  brightness;        // 0..100 %
  bool     autoBrightness;    // use LDR on A0
  bool     backlightInverted; // active-low backlight
  uint8_t  rotation;          // 0..3 screen orientation

  // --- Feature slices ---
  ClockSettings   clock;
  DisplaySettings display;   // panel colour correction
  AuthSettings    auth;      // optional web UI password
#if USP_MINI_MQTT
  MqttSettings    mqtt;      // optional MQTT / Home Assistant report
#endif

#if USP_MINI_AIDA64
  Aida64Settings aida64;
#endif
  char hub[uspmini::kHubSize] = {};   // the USP Hub at home, "192.168.1.10:8080"; "" = none
#if USP_MINI_ALERT_RELAY
  RelaySettingsBox alertRelay;   // optional alert server at home
#endif
  void setDefaults();
};

// Persistence
bool settingsBegin();                       // mount LittleFS
bool settingsMounted();                     // last settingsBegin result, not media health
bool loadSettings(Settings& s);             // false => defaults applied
bool saveSettings(const Settings& s);
bool factoryReset(Settings& s);             // commit defaults; false on failure

// JSON <-> struct. `includeSecrets=false` masks passwords for the web API.
void settingsToJson(const Settings& s, JsonObject root, bool includeSecrets);
bool settingsValidApPassword(JsonVariantConst value);
void settingsApplyJson(Settings& s, JsonObjectConst root); // partial update allowed
