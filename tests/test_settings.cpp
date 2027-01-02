// Host test of the panel settings (src/Settings.cpp): the real code that
// reads, checks, keeps and saves the settings is built here on a computer,
// with small stand-ins for the chip and the file system
// (tests/host_settings).
//
// It checks that:
// - a new panel starts with the expected settings, and settings written
//   as JSON and read back stay the same;
// - passwords and keys reach the settings file, never the web page;
// - a settings file of older firmware is taken over (old network names,
//   old Wi-Fi keys, no language, no keys of newer screens);
// - a wrong value keeps the old setting, and a value of a wrong kind in
//   the important places marks the settings as not to be trusted;
// - the page password, the Wi-Fi list and the brightness rules hold;
// - a failed save keeps the old file, and the file system is formatted
//   only on a first install.
//
// Build and run from the project folder (tools/run_host_tests.py does the same):
//   g++ -std=c++17 -I tests/host_settings -I src -I <ArduinoJson folder>
//     tests/test_settings.cpp -o /tmp/t && /tmp/t
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

#include "Settings.cpp"
#include "MiniWidget.h"   // USP_MINI_WIDGETS: is the home server screen built
#include "MiniMeds.h"
#include "MiniSports.h"   // USP_MINI_SPORTS: is the Formula 1 screen built

// The objects the Arduino core gives to the firmware.
HostSerial Serial;
HostEsp ESP;
HostWiFi WiFi;
HostUpdate Update;
HostMdns MDNS;
HostFs LittleFS;

namespace {

int failed = 0;

// Count a failed check and say which one it was.
void expect(const char* what, bool ok) {
  if (ok) return;
  ++failed;
  std::printf("FAIL: %s\n", what);
}

// The settings of a new panel.
Settings fresh() {
  Settings s;
  s.setDefaults();
  return s;
}

// Take the JSON text `json` into `s`, as a save from the page does.
// True while the settings can still be trusted.
bool apply(Settings& s, const char* json) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) {
    expect(json, false);   // a mistake in the test itself
    return false;
  }
  settingsApplyJson(s, doc.as<JsonObjectConst>());
  return !s.integrityFailed;
}

// The settings as JSON text: for the file (`secrets`) or for the page.
std::string text(const Settings& s, bool secrets) {
  JsonDocument doc;
  settingsToJson(s, doc.to<JsonObject>(), secrets);
  std::string out;
  serializeJson(doc, out);
  return out;
}

// True when `part` is found in `whole`.
bool has(const std::string& whole, const char* part) {
  return whole.find(part) != std::string::npos;
}

// Start the panel with `config` as its settings file (nullptr: the file
// is missing, but the volume is ours). True when the settings were loaded.
bool boot(Settings& s, const char* config) {
  LittleFS = HostFs();
  ESP = HostEsp();
  LittleFS.files["/usp-mini"] = "USP Mini\n";
  if (config) LittleFS.files["/config.json"] = config;
  settingsBegin();
  return loadSettings(s);
}

// Settings that differ from a new panel in every group, as JSON.
const char* const kFull = R"({
  "hostname": "kitchen", "apSsid": "Panel", "apPass": "hotspot-pass",
  "wifi": [{"ssid": "Home", "pass": "home-pass-1"}, {"ssid": "Garage", "pass": ""}],
  "brightness": 80, "backlightInverted": true, "rotation": 2,
  "clock": {
    "tz": "America/New_York", "tzPosix": "EST5EDT,M3.2.0,M11.1.0", "lang": "en",
    "weatherLocation": {"id": 5128581, "label": "New York", "lat": 40.71, "lon": -74.01},
    "weather2Location": {"id": 1850147, "label": "Tokyo", "lat": 35.69, "lon": 139.69},
    "miniWeatherLayout": 1, "miniForecastDays": 5, "miniScreens": 2051, "miniRotateSec": 30,
    "miniRotation": {"sec": [0, 40, 0, 20], "pin": 1, "events": 3},
    "miniOwn": [{"on": true, "at": 1, "layout": "Дім|c30|120|n1420270101Новий рік"},
                {"on": false, "at": 17, "layout": ""}],
    "miniAlertPriority": false, "miniAlertInRotation": true, "miniAlerts": false,
    "miniOffAbroad": 3, "miniAlertRegion": 14,
    "miniDistrict": {"key": "district-1", "name": "Район"},
    "miniMap": {"views": 3, "kinds": true, "region": 9999, "occupied": true},
    "miniTimeFormat": 1, "miniDateFormat": 0, "miniAlertDuration": false,
    "miniAlertFrame": true, "miniTheme": 2, "miniDotsOff": 17, "miniBackground": "#102030", "miniSecondsPosition": 1, "miniClockFace": 1,
    "miniClockColors": {"digits": "#ff8800", "date": "#00ff00"},
    "miniCurrency": {"source": 1, "list": 5}, "miniFuel": 3, "miniAirOn": true,
    "miniSports": {"views": 114, "football": 1, "remind": 30},
    "miniEvents": "2027-01-05 18:30 n 30 Стоматолог\n2027-03-08 --:-- y 0 Birthday",
    "miniWeatherLines": 5, "miniWeatherMotion": true, "miniPowerLayout": 2, "miniPowerLargeCells": true,
    "miniPower": {"operator": "dtek-kyiv", "group": "3.1"},
    "miniShelly": {"host": "192.168.1.50", "type": 1, "phase": 2},
    "miniSvitlobot": {"mode": 1, "offSec": 180, "key": "channel-key-1", "host": "192.168.1.7"},
    "clock2": {"tz": "Asia/Tokyo", "tzPosix": "JST-9", "label": "ТОКІО"},
    "worldClocks": [{"tz": "Europe/London", "tzPosix": "GMT0BST,M3.5.0/1,M10.5.0", "label": "ЛОНДОН"},
                    {"tz": "Asia/Kolkata", "tzPosix": "IST-5:30", "label": "ДЕЛІ"}],
    "nightEnabled": true, "nightStart": "23:15", "nightEnd": "06:45", "nightLevel": 10,
    "miniSaveNight": true, "miniSaveBattery": 25, "miniSaveLevel": 15,
    "miniCurfewOn": true, "miniCurfewStart": "00:30", "miniCurfewEnd": "04:30",
    "sunEnabled": true, "sunLow": 15, "sunRise": 30, "sunSet": 90, "sunOverlap": 2,
    "miniBetaUpdates": true, "miniHistory": true
  },
  "display": {"colorOrder": "bgr", "invert": true, "rGain": 90, "gGain": 110, "bGain": 120},
  "auth": {"user": "owner", "pass": "page-pass-1"}
})";

// A new panel: open setup hotspot, Kyiv, Ukrainian, no page password.
void defaults() {
  const Settings s = fresh();
  expect("a new panel can be trusted", !s.integrityFailed && !s.apBlocked);
  expect("a new panel has no Wi-Fi", s.wifiCount == 0);
  expect("default names", s.hostname == "usp-mini" && s.apSsid == "USP-mini-Setup");
  expect("the setup hotspot is open", s.apPass.length() == 0);
  expect("default brightness", s.brightness == 50 && !s.autoBrightness);
  const ClockSettings& c = s.clock;
  expect("default zone is Kyiv", c.tz == "Europe/Kyiv" && c.tzPosix == DEFAULT_TZ_POSIX);
  expect("default language", c.lang == "uk");
  expect("default clock has plain digits", c.miniClockFace == 0);
  expect("default weather picture stands still", !c.miniWeatherMotion);
  expect("default alerts: Kyiv, on, first", c.miniAlertRegion == 31 && c.miniAlertsOn &&
                                              c.miniAlertPriority && !c.miniDistrictKey[0]);
  expect("default weather is the first city", c.weatherCity == 0 && c.lat != 0 && c.lon != 0);
  expect("no second weather place, no other clocks",
         !c.weather2Name[0] && !c.clock2Posix[0] && !c.worldClocks[0].posix[0]);
  expect("night and sun schedules are off", !c.nightEnabled && !c.sunEnabled);
  expect("no page password", s.auth.user == "admin" && s.auth.pass.length() == 0);
}

// Settings written as JSON and read into a new panel come out the same.
void roundTrip() {
  Settings a = fresh();
  expect("the full settings are taken", apply(a, kFull));
  expect("five forecast days are kept", a.clock.miniForecastDays == 5);
  expect("the place abroad is kept", a.clock.weatherCity == 255 &&
                                       !strcmp(a.clock.weatherName, "New York") &&
                                       std::fabs(a.clock.lon + 74.01f) < 0.001f);
  expect("the look of the clock is kept", a.clock.miniClockFace == 1);
  expect("the moving weather picture is kept", a.clock.miniWeatherMotion);
  expect("a wrong value does not stop the weather picture",
         apply(a, R"({"clock":{"miniWeatherMotion":"no"}})") && a.clock.miniWeatherMotion);
  expect("an unknown look of the clock is not taken",
         apply(a, R"({"clock":{"miniClockFace":9}})") && a.clock.miniClockFace == 1);
  expect("the second place is kept", !strcmp(a.clock.weather2Name, "Tokyo"));
  expect("two world clocks are kept", !strcmp(a.clock.worldClocks[1].posix, "IST-5:30") &&
                                        !a.clock.worldClocks[2].posix[0]);
  const std::string file = text(a, true);
  Settings b = fresh();
  expect("the file text is taken", apply(b, file.c_str()));
  expect("file text read back is the same", text(b, true) == file);
  expect("it differs from a new panel", file != text(fresh(), true));
}

// The statistics of 7 and 30 days are gone; a panel that showed them shows
// today instead, by the device that tells about the mains.
void retiredStatistics() {
  using uspmini::PowerLayout;
  // A build without the power screens has no comparison: the usual look.
  const auto today = [](PowerLayout layout) {
    return uint8_t(USP_MINI_POWER ? layout : PowerLayout::Bands);
  };
  Settings s = fresh();
  expect("statistics without a device become the usual look",
         apply(s, R"({"clock":{"miniPowerLayout":5}})") &&
             s.clock.miniPowerLayout == uint8_t(PowerLayout::Bands));
  expect("statistics with a pinged device become its comparison",
         apply(s, R"({"clock":{"miniPowerLayout":5,
           "miniSvitlobot":{"mode":3,"offSec":120,"host":"192.168.1.7"}}})") &&
             s.clock.miniPowerLayout == today(PowerLayout::CompareHost));
  expect("statistics with a Shelly become its comparison",
         apply(s, R"({"clock":{"miniPowerLayout":5,
           "miniShelly":{"host":"192.168.1.50","type":0,"phase":0}}})") &&
             s.clock.miniPowerLayout == today(PowerLayout::Compare));
  expect("the next save has no statistics",
         text(s, true).find("\"miniPowerLayout\":5") == std::string::npos);
}

// The views of the sports screen: a new panel, and one with the settings of
// an older firmware, shows the race calendar as before.
void sportsViews() {
  Settings s = fresh();
  expect("a new panel shows the race calendar", s.clock.miniSportsViews == 1 &&
                                                s.clock.miniFootball == 0);
  expect("views and competition are taken",
         apply(s, R"({"clock":{"miniSports":{"views":48,"football":4}}})") &&
         s.clock.miniSportsViews == 48 && s.clock.miniFootball == 4);
  expect("they are saved", has(text(s, false), R"("miniSports":{"views":48,"football":4,"remind":0})"));
  expect("settings without them change nothing", apply(s, R"({"clock":{"miniRotateSec":20}})") &&
         s.clock.miniSportsViews == 48 && s.clock.miniFootball == 4);
  apply(s, R"({"clock":{"miniSports":{"views":0,"football":6}}})");
  apply(s, R"({"clock":{"miniSports":{"views":256,"football":-1,"remind":5}}})");
  apply(s, R"({"clock":{"miniSports":"on"}})");
  expect("wrong values are left out", s.clock.miniSportsViews == 48 && s.clock.miniFootball == 4 &&
                                      s.clock.miniSportsRemind == 0);
  expect("a reminder before races and matches is taken",
         apply(s, R"({"clock":{"miniSports":{"remind":60}}})") && s.clock.miniSportsRemind == 60 &&
         s.clock.miniSportsViews == 48);
}

// The owner's events (src/MiniEvents.h): the list is taken whole or not at
// all; a build without the events keeps none.
void ownEvents() {
  Settings s = fresh();
  expect("a new panel has no events", s.clock.miniEvents.length() == 0);
  const char* const list = R"({"clock":{"miniEvents":"2027-01-05 18:30 n 30 A\n2027-03-08 --:-- y 0 B"}})";
  apply(s, list);
  expect("a list is taken", bool(s.clock.miniEvents.length()) == bool(USP_MINI_EVENTS));
  expect("and saved", has(text(s, false), "18:30 n 30 A") == bool(USP_MINI_EVENTS));
  const String kept = s.clock.miniEvents;
  apply(s, R"({"clock":{"miniEvents":"2027-01-05 18:30 n 30 A\n2027-01-05 25:30 n 30 B"}})");
  apply(s, R"({"clock":{"miniEvents":7}})");
  apply(s, R"({"clock":{"miniRotateSec":20}})");
  expect("a list with a mistake changes nothing", s.clock.miniEvents == kept);
  // A copy of the settings that lost the list for lack of memory is noticed.
  Settings copy = s;
  expect("a copy has the same events", uspmini::sameSettingsStrings(s, copy));
  copy.clock.miniEvents = "";
  expect("a lost list is noticed",
         uspmini::sameSettingsStrings(s, copy) == !bool(USP_MINI_EVENTS));
  apply(s, R"({"clock":{"miniEvents":""}})");
  expect("an empty list removes the events", s.clock.miniEvents.length() == 0);
}

// The owner's medicines (src/MiniMeds.h): like the events, whole or not at all.
void ownMeds() {
  Settings s = fresh();
  expect("a new panel has no medicines", s.clock.miniMeds.length() == 0 && !s.clock.miniMedsPrivate);
  apply(s, R"({"clock":{"miniMeds":"1111100 2027-01-05 15:20 ---------- 08:00,20:00 A|1 tablet","miniMedsPrivate":true}})");
  expect("medicines are taken", bool(s.clock.miniMeds.length()) == bool(USP_MINI_MEDS) &&
                                s.clock.miniMedsPrivate == bool(USP_MINI_MEDS));
  expect("and saved", has(text(s, false), "08:00,20:00 A|1 tablet") == bool(USP_MINI_MEDS));
  const String kept = s.clock.miniMeds;
  apply(s, R"({"clock":{"miniMeds":"1111100 2027-01-05 15:20 ---------- 25:00 A|1 tablet"}})");
  expect("a list with a mistake changes nothing", s.clock.miniMeds == kept);
  // The answers are read again when the list has a new number.
  const uint16_t number = s.clock.miniMedsList;
  apply(s, R"({"clock":{"miniMeds":"1111100 2027-01-05 15:20 ---------- 08:00,20:00 A|1 tablet","miniMedsPrivate":true}})");
  expect("the same list keeps its number", s.clock.miniMedsList == number);
  apply(s, R"({"clock":{"miniMeds":"1111100 2027-01-05 15:20 ---------- 08:00,20:00 B|1 tablet"}})");
  expect("another list has another number", (s.clock.miniMedsList != number) == bool(USP_MINI_MEDS));
  s.clock.miniMeds = kept;
  Settings copy = s;
  copy.clock.miniMeds = "";
  expect("a lost list is noticed", uspmini::sameSettingsStrings(s, copy) == !bool(USP_MINI_MEDS));
}

// Own times, the pinned screen and the events ("miniRotation"). A build
// without them (-D USP_MINI_SMART_ROTATION=0) leaves them at "none".
void rotationWishes() {
  Settings s = fresh();
  const uspmini::ScreenPlan& plan = s.clock.miniScreenPlan;
  expect("a new panel: nothing pinned, no events, one time",
         plan.pinned == uspmini::kNoPin && !plan.events && !plan.seconds[0]);
  expect("wishes are taken", apply(s, R"({"clock":{"miniRotation":{"sec":[60],"pin":0,"events":1}}})"));
  const bool built = USP_MINI_SMART_ROTATION;
  expect("each wish has its place", plan.seconds[0] == (built ? 60 : 0) && plan.events == built &&
                                        plan.pinned == (built ? 0 : uspmini::kNoPin));
  apply(s, R"({"clock":{"miniRotateSec":20,"miniRotation":{"sec":[9],"pin":7}}})");
  expect("a wrong wish keeps them all, the rest is taken",
         plan.seconds[0] == (built ? 60 : 0) && s.clock.miniRotateSec == 20);
}

// The screens the owner builds ("miniOwn"). A build without them
// (-D USP_MINI_OWN_SCREENS=0) never has one in the rotation.
uspmini::ScreenMask ownOn(const Settings& s) {
  return s.clock.builtScreens() & uspmini::kOwnPageMask;
}
void ownScreens() {
  Settings s = fresh();
  expect("a new panel: no own screens", !ownOn(s) && !s.clock.wantsHomeValues());
  expect("own screens are taken", apply(s, R"({"clock":{"miniOwn":[
      {"on":true,"at":3,"layout":"A|c30|w20"},{"on":true,"at":0,"layout":""}]}})"));
  const bool built = USP_MINI_OWN_SCREENS;
  expect("in the rotation: on and built", ownOn(s) == (built ? uspmini::kOwn1PageMask : 0) &&
                                              s.clock.miniScreenOrder.ids[built ? 3 : 16] == 16);
  expect("what they need", s.clock.ownNeeds('w', 'w') == built && !s.clock.wantsHomeValues());
  apply(s, R"({"clock":{"miniOwn":[{"on":true,"at":5,"layout":"B|c90"},{"on":false,"at":0,"layout":""}]}})");
  expect("a wrong list keeps the old one", s.clock.ownNeeds('w', 'w') == built);
  // Back to firmware that does not know a row: both screens are empty and
  // the other settings stay. The file keeps the screens until a save.
  Settings older;
  boot(older, R"({"brightness":37,"clock":{"miniOwn":[
      {"on":true,"at":5,"layout":"B|Z20"},{"on":true,"at":0,"layout":"A|c30"}]}})");
  expect("an unknown row: no own screens", !ownOn(older) && older.brightness == 37);
  expect("the file is not changed", has(LittleFS.files["/config.json"], "B|Z20"));
  boot(older, R"({"clock":{"miniOwn":[
      {"on":true,"at":5,"layout":"B|r20|A20"},{"on":false,"at":0,"layout":""}]}})");
  expect("the rows of the panel's own state", ownOn(older) == (built ? uspmini::kOwn1PageMask : 0) &&
                                                  !older.clock.wantsHomeValues() &&
                                                  !older.clock.ownNeeds('w', 'w'));
  apply(s, R"({"clock":{"miniOwn":[{"on":true,"at":5,"layout":"B|210"},{"on":false,"at":0,"layout":""}]}})");
  expect("values of the home server are wanted", s.clock.wantsHomeValues() == built);
  apply(s, R"({"clock":{"miniOwn":[{"on":false,"at":5,"layout":"B|210"},{"on":false,"at":0,"layout":""}]}})");
  expect("not for a screen that is off", !s.clock.wantsHomeValues() && !ownOn(s));
#if USP_MINI_OWN_SCREENS
  // A copy of the settings that lost a text for lack of memory is noticed.
  Settings copy = s;
  expect("a copy has the same texts", uspmini::sameSettingsStrings(s, copy));
  copy.clock.miniOwn[0].layout = "";
  expect("a lost own screen is noticed", !uspmini::sameSettingsStrings(s, copy));
#endif
}

// Status dots the owner took away: none on a new panel or after an update
// from a version without this setting; a wrong value changes nothing.
void dotsTakenAway() {
  Settings a = fresh();
  expect("every status dot is shown by default", a.clock.miniDotsOff == 0);
  expect("the last dot can be taken away",
         apply(a, R"({"clock":{"miniDotsOff":16}})") && a.clock.miniDotsOff == 16);
  apply(a, R"({"clock":{"miniDotsOff":32}})");
  apply(a, R"({"clock":{"miniDotsOff":-1}})");
  apply(a, R"({"clock":{"miniDotsOff":true}})");
  expect("a wrong value keeps the choice", a.clock.miniDotsOff == 16);
  const std::string file = text(a, true);
  Settings b;
  expect("the choice is kept after a restart",
         boot(b, file.c_str()) && b.clock.miniDotsOff == 16);
  expect("the page gets the choice back", has(text(b, false), "\"miniDotsOff\":16"));
}

/** The dots taken away after an update from 0.6.1 or 0.6.2: `clock` has the
 *  settings of the screens, `more` other settings (", ..." or ""). */
int dotsAfterUpdate(const std::string& clock, const std::string& more = "") {
  Settings s;
  boot(s, ("{\"clock\":{" + clock + "}" + more + "}").c_str());
  return s.clock.miniDotsOff;
}

// 0.6.1 and 0.6.2 kept the screens without dots. Dots hidden on every screen
// shown stay hidden after the update; another choice is dropped.
void dotsOfOlderVersions() {
  expect("no dots on any screen of the rotation: no dots",
         dotsAfterUpdate(R"("miniScreens":3,"miniDotsHidden":7)") == 31);
  expect("dots hidden on one screen of two: all dots",
         dotsAfterUpdate(R"("miniScreens":3,"miniDotsHidden":1)") == 0);
  expect("no dots hidden: all dots", dotsAfterUpdate(R"("miniScreens":3,"miniDotsHidden":0)") == 0);
  expect("the new setting comes first",
         dotsAfterUpdate(R"("miniScreens":3,"miniDotsHidden":7,"miniDotsOff":2)") == 2);
  Settings s;
  boot(s, R"({"clock":{"miniScreens":1,"miniDotsHidden":1}})");
  expect("the old setting is not written again", !has(text(s, true), "miniDotsHidden"));
}

// The same with screens that are not in "miniScreens": the two screens the
// owner builds (bits 16 and 17) and the PC screen (bit 2). A screen the
// build leaves out has no dots to keep.
void dotsOfOlderVersionsOtherScreens() {
  const int kept = USP_MINI_OWN_SCREENS ? 0 : 31;   // dots shown on an own screen
  const std::string first = R"("miniScreens":1,"miniOwn":[{"on":true,"at":1,"layout":"Home|c30"},)"
                            R"({"on":false,"at":2,"layout":"B|c30"}],"miniDotsHidden":)";
  const std::string second = R"("miniScreens":1,"miniOwn":[{"on":false,"at":1,"layout":""},)"
                             R"({"on":true,"at":2,"layout":"B|c30"}],"miniDotsHidden":)";
  expect("dots shown on the first own screen", dotsAfterUpdate(first + "1") == kept);
  expect("dots hidden there too; the second is off", dotsAfterUpdate(first + "65537") == 31);
  expect("dots shown on the second own screen", dotsAfterUpdate(second + "1") == kept);
  expect("dots hidden there too", dotsAfterUpdate(second + "131073") == 31);

  const std::string pc = R"(,"aida64":{"enabled":true,"host":"192.168.1.9","port":8080})";
  expect("dots shown on the PC screen",
         dotsAfterUpdate(R"("miniScreens":1,"miniDotsHidden":1)", pc) == (USP_MINI_AIDA64 ? 0 : 31));
  expect("dots hidden there too", dotsAfterUpdate(R"("miniScreens":1,"miniDotsHidden":5)", pc) == 31);

  // The outage schedule (8) has no check box in a build without it.
  expect("a screen the build leaves out does not count",
         dotsAfterUpdate(R"("miniScreens":9,"miniDotsHidden":1)") == (USP_MINI_POWER ? 0 : 31));
  // Two cities on one screen: the second had no check box of its own.
  expect("both cities on one weather screen",
         dotsAfterUpdate(R"("miniScreens":1026,"miniWeatherLayout":1,"miniDotsHidden":2)") == 31);
}

// The row "Average" of the fuel screen (bit 64 of "miniFuel") is kept by
// every build, also by one without the row (tests/test_settings_average_off.cpp
// builds this same file with USP_MINI_FUEL_AVERAGE=0): a backup moves
// between builds and nothing is lost.
void fuelAverageChoice() {
  Settings a = fresh();
  expect("the average with a chain is taken", apply(a, R"({"clock":{"miniFuel":65}})") &&
                                                  a.clock.miniFuelList == 65);
  const std::string file = text(a, true);
  Settings b;
  expect("the average is kept after a restart",
         boot(b, file.c_str()) && b.clock.miniFuelList == 65);
  expect("the page gets the average back", has(text(b, false), "\"miniFuel\":65"));
  expect("only the average is a valid choice",
         apply(b, R"({"clock":{"miniFuel":64}})") && b.clock.miniFuelList == 64);
  expect("five rows are still too many",
         apply(b, R"({"clock":{"miniFuel":79}})") && b.clock.miniFuelList == 64);
}

// Passwords and keys are in the file text and not in the page text.
void secrets() {
  Settings s = fresh();
  apply(s, kFull);
  const std::string file = text(s, true), page = text(s, false);
  for (const char* secret : {"home-pass-1", "hotspot-pass", "page-pass-1"}) {
    expect(secret, has(file, secret) && !has(page, secret));
  }
  expect("the page learns only that they are set",
         has(page, "\"apPassSet\":true") && has(page, "\"passSet\":true"));
#if USP_MINI_POWER   // the SvitloBot key exists only in builds with power screens
  expect("channel-key-1", has(file, "channel-key-1") && !has(page, "channel-key-1"));
  expect("the page learns only that the SvitloBot key is set", has(page, "\"keySet\":true"));
#endif
  // The page sends the settings back without the secrets: they are kept.
  Settings again = s;
  expect("the page text is taken", apply(again, page.c_str()));
  expect("a save from the page keeps every secret", text(again, true) == file);
}

// MQTT settings (this is a build with MQTT). A build without MQTT leaves
// them out (tests/test_settings_no_mqtt.cpp).
void mqttSettings() {
  Settings s;
  expect("a file with MQTT settings is loaded",
         boot(s, R"({"mode":"mini","mqtt":{"enabled":true,"discovery":false,
                      "host":"192.168.1.10","port":1884,"user":"panel",
                      "pass":"broker-secret","topic":"home/panel"}})"));
  expect("the broker settings are taken",
         s.mqtt.enabled && !s.mqtt.discovery && std::string(s.mqtt.host) == "192.168.1.10" &&
             s.mqtt.port == 1884 && std::string(s.mqtt.user) == "panel" &&
             std::string(s.mqtt.pass) == "broker-secret" &&
             std::string(s.mqtt.topic) == "home/panel");
  const std::string file = text(s, true), page = text(s, false);
  expect("the broker password reaches the file, never the page",
         has(file, "broker-secret") && !has(page, "broker-secret"));
  expect("the page gets the MQTT settings", has(page, "\"mqtt\"") && has(page, "\"port\":1884"));
  // The page sends the settings back without the password: it is kept.
  Settings again = s;
  expect("the page text is taken", apply(again, page.c_str()));
  expect("a save from the page keeps the broker password", text(again, true) == file);
  // A wrong object changes nothing and does not spoil the other settings.
  expect("a wrong mqtt object leaves the settings trusted",
         apply(again, R"({"mqtt":{"host":"10.0.0.5","port":70000}})"));
  expect("a wrong mqtt object changes nothing", text(again, true) == file);
}

// A settings file of firmware before USP Mini: no language, no zone.
void oldFirmwareFile() {
  Settings s;
  expect("an old file is loaded",
         boot(s, R"({"hostname":"smalltv-b2c3","apSsid":"SmallTV-Setup","mode":"clock",
                      "staSsid":"Home","staPass":"home-pass-1","brightness":70,
                      "clock":{"tz":"","tzPosix":"UTC0","lang":"en"}})"));
  expect("the old default network name is replaced", s.hostname == "usp-mini");
  expect("the old hotspot name is replaced", s.apSsid == "USP-mini-Setup");
  expect("the old Wi-Fi keys give the first network",
         s.wifiCount == 1 && s.wifi[0].ssid == "Home" && s.wifi[0].pass == "home-pass-1");
  expect("other values are kept", s.brightness == 70);
  expect("the language becomes Ukrainian", s.clock.lang == "uk");
  expect("an unset zone becomes Kyiv",
         s.clock.tz == "Europe/Kyiv" && s.clock.tzPosix == DEFAULT_TZ_POSIX);
  expect("screens of newer firmware keep their defaults",
         s.clock.miniScreens == uspmini::kDefaultScreens &&
             s.clock.miniScreenOrder == uspmini::kDefaultScreenOrder &&
             !s.clock.weather2Name[0] && !s.clock.worldClocks[0].posix[0]);

  expect("an old file with a chosen zone is loaded",
         boot(s, R"({"hostname":"smalltv","clock":{"tz":"Europe/Rome",
                      "tzPosix":"CET-1CEST,M3.5.0,M10.5.0/3"}})"));
  expect("the short old name is replaced too", s.hostname == "usp-mini");
  expect("a zone the owner chose is kept", s.clock.tz == "Europe/Rome");
}

// A file of USP Mini itself: names and language are the owner's.
void ownFile() {
  Settings s;
  expect("a file of this firmware is loaded",
         boot(s, R"({"hostname":"kitchen","apSsid":"Panel","mode":"mini",
                      "clock":{"lang":"en","tz":"Etc/UTC","tzPosix":"UTC0","weatherCity":5}})"));
  expect("a chosen network name is kept", s.hostname == "kitchen" && s.apSsid == "Panel");
  expect("the chosen language and UTC are kept",
         s.clock.lang == "en" && s.clock.tzPosix == "UTC0");
  const auto preset = uspmini::city(5);
  expect("a city of the list brings its place on the map",
         s.clock.weatherCity == 5 && s.clock.lat == preset.lat && s.clock.lon == preset.lon);
  expect("the marker file is there", LittleFS.exists("/usp-mini"));

  Settings other;
  ESP.chipId = 0x00a1ffff;
  LittleFS.files["/config.json"] = R"({"hostname":"smalltv-b2c3","mode":"mini"})";
  expect("loaded on another chip", loadSettings(other));
  expect("a name like the old default of another chip is kept",
         other.hostname == "smalltv-b2c3");
}

// Numbers outside their range: the old value stays or the nearest end is taken.
void wrongNumbers() {
  Settings s = fresh();
  apply(s, R"({"brightness":150,"rotation":7,"clock":{"nightLevel":300,"sunRise":500,
              "miniRotateSec":4,"miniTimeFormat":3,"miniScreens":70000,"miniFuel":0,
              "miniAlertRegion":7,"weatherCity":26,"miniOffAbroad":4,
              "nightStart":"25:00","miniCurfewEnd":"soon"},
              "display":{"rGain":10,"bGain":500,"colorOrder":"xyz"}})");
  expect("wrong numbers do not spoil the settings", !s.integrityFailed);
  expect("brightness stops at 100", s.brightness == 100);
  expect("rotation keeps its two low bits", s.rotation == 3);
  expect("night level and fade stop at their ends", s.clock.nightLevel == 100 && s.clock.sunRise == 120);
  expect("a too short rotation keeps the old one", s.clock.miniRotateSec == 15);
  expect("an unknown time format keeps the old one", s.clock.miniTimeFormat == 2);
  expect("an impossible screen list keeps the old one",
         s.clock.miniScreens == uspmini::kDefaultScreens);
  expect("an empty fuel list keeps the old one", s.clock.miniFuelList == uspmini::kFuelDefault);
  expect("an unknown region keeps Kyiv", s.clock.miniAlertRegion == 31);
  expect("an unknown city keeps the first", s.clock.weatherCity == 0);
  expect("wrong hours keep the old ones",
         s.clock.nightStartMin == DEFAULT_NIGHT_START_MIN && s.clock.miniCurfewEndMin == 300);
  expect("colour gains stop at 50 and 150", s.display.rGain == 50 && s.display.bGain == 150);
  expect("an unknown colour order means automatic", s.display.colorOrder == COLOR_ORDER_AUTO);

  apply(s, R"({"brightness":"80","clock":{"miniScreens":0,"miniRotateSec":300,"nightStart":"06:30"}})");
  expect("a number given as text is not taken", s.brightness == 100);
  expect("no screens at all leaves the clock", s.clock.miniScreens == uspmini::kTimePageMask);
  expect("the ends of a range are taken", s.clock.miniRotateSec == 300);
  expect("good hours are taken", s.clock.nightStartMin == 390);
}

// Colours: "#rrggbb" is taken, "" means the usual colour, the rest is ignored.
void colours() {
  Settings s = fresh();
  apply(s, R"({"clock":{"miniBackground":"#12ab3F","miniClockColors":{"digits":"#ff0000","date":"red"}}})");
  expect("a colour is taken", s.clock.miniBackground == 0x12ab3f);
  expect("each part has its own colour",
         s.clock.miniClockColors[0] == 0xff0000 && s.clock.miniClockColors[3] == uspmini::kNoOwnColor);
  apply(s, R"({"clock":{"miniBackground":"#12345","miniClockColors":{"digits":"#gg0000"}}})");
  expect("a wrong colour keeps the old one",
         s.clock.miniBackground == 0x12ab3f && s.clock.miniClockColors[0] == 0xff0000);
  apply(s, R"({"clock":{"miniBackground":"","miniClockColors":{"digits":""}}})");
  expect("an empty colour gives the usual one back",
         s.clock.miniBackground == kDefaultBackground &&
             s.clock.miniClockColors[0] == uspmini::kNoOwnColor);
}

// The colour theme. A build without the themes (-D USP_MINI_THEMES=0)
// always has the usual one.
void themes() {
  Settings s = fresh();
  expect("a new panel has the usual theme", s.clock.miniTheme == 0);
  apply(s, R"({"clock":{"miniTheme":3}})");
  const uint8_t chosen = USP_MINI_THEMES ? 3 : 0;
  expect("a theme is taken", s.clock.miniTheme == chosen);
  for (const char* json : {R"({"clock":{"miniTheme":5}})", R"({"clock":{"miniTheme":-1}})",
                           R"({"clock":{"miniTheme":"1"}})", R"({"clock":{"miniTheme":null}})"})
    apply(s, json);
  expect("an unknown theme keeps the old one", s.clock.miniTheme == chosen);
}

// Energy saving is off in a new panel. A wrong value keeps the old one. A
// build without it (-D USP_MINI_SAVING=0) keeps the defaults.
void energySaving() {
  Settings s = fresh();
  const ClockSettings& c = s.clock;
  expect("a new panel does not save energy",
         !c.miniSaveNight && !c.miniSaveBattery && c.miniSaveLevel == uspmini::kSavingLevelDefault);
  apply(s, R"({"clock":{"miniSaveNight":true,"miniSaveBattery":40,"miniSaveLevel":0}})");
  const bool built = USP_MINI_SAVING;
  const auto kept = [&] {
    return c.miniSaveNight == built && c.miniSaveBattery == (built ? 40 : 0) &&
           c.miniSaveLevel == (built ? 0 : uspmini::kSavingLevelDefault);
  };
  expect("energy saving is taken", kept());
  apply(s, R"({"clock":{"miniSaveNight":1,"miniSaveBattery":4,"miniSaveLevel":101}})");
  apply(s, R"({"clock":{"miniSaveNight":null,"miniSaveBattery":"30","miniSaveLevel":-1}})");
  apply(s, R"({"clock":{"miniSaveBattery":91}})");
  expect("wrong energy saving values keep the old ones", kept());
  apply(s, R"({"clock":{"miniSaveBattery":0}})");
  expect("the battery can be left out again", c.miniSaveBattery == 0);
}

// A value of a wrong kind in a text or a group: the settings are not trusted.
void wrongKinds() {
  for (const char* json : {R"({"hostname":5})", R"({"apSsid":true})", R"({"wifi":"Home"})",
                           R"({"wifi":["Home"]})", R"({"staSsid":7})", R"({"clock":5})",
                           R"({"clock":{"tz":7}})", R"({"clock":{"lang":1}})",
                           R"({"auth":"admin"})", R"({"auth":{"pass":5}})",
                           R"({"auth":{"enabled":"yes"}})", R"({"auth":{"removePass":1}})"}) {
    Settings s = fresh();
    expect(json, !apply(s, json));
    Settings loaded;
    expect(json, !boot(loaded, json) && loaded.apBlocked);
  }
  Settings s = fresh();
  expect("an unknown language is not an error", apply(s, R"({"clock":{"lang":"de"}})"));
  expect("an unknown language keeps the old one", s.clock.lang == "uk");
  expect("settings that are not trusted take nothing more",
         !apply(s, R"({"hostname":5})") && !apply(s, R"({"hostname":"kitchen"})") &&
             s.hostname == "usp-mini");
  expect("and they are not saved", !saveSettings(s));
}

// The place of the weather: a searched place, a city of the list, a second place.
void places() {
  Settings s = fresh();
  apply(s, R"({"clock":{"weatherLocation":{"id":2643743,"label":"London","lat":51.51,"lon":-0.13},
              "weatherCity":3}})");
  expect("a searched place wins over a city of the list",
         s.clock.weatherCity == 255 && s.clock.weatherId == 2643743);
  for (const char* bad : {R"({"id":1,"label":"North","lat":95,"lon":0})",
                          R"({"id":1,"label":"East","lat":0,"lon":181})",
                          R"({"id":1,"label":"","lat":0,"lon":0})",
                          R"({"id":-1,"label":"Minus","lat":0,"lon":0})",
                          R"({"id":1,"label":"Text","lat":"50","lon":0})", "5"}) {
    const std::string json = std::string(R"({"clock":{"weatherLocation":)") + bad +
                             R"(,"weather2Location":)" + bad + "}}";
    apply(s, json.c_str());
    expect(bad, !strcmp(s.clock.weatherName, "London") && !s.clock.weather2Name[0]);
  }
  const std::string longName(65, 'a');
  apply(s, (R"({"clock":{"weatherLocation":{"id":1,"lat":0,"lon":0,"label":")" + longName + "\"}}}").c_str());
  expect("a too long place name is refused", !strcmp(s.clock.weatherName, "London"));

  apply(s, R"({"clock":{"weather2Location":{"id":1850147,"label":"Tokyo","lat":35.69,"lon":139.69}}})");
  expect("the second place is taken, the main one stays",
         !strcmp(s.clock.weather2Name, "Tokyo") && !strcmp(s.clock.weatherName, "London"));
  apply(s, R"({"clock":{"weatherCity":3}})");
  expect("a city of the list replaces the searched place",
         s.clock.weatherCity == 3 && !s.clock.weatherName[0] && s.clock.weatherId == 0 &&
             s.clock.lat == uspmini::city(3).lat);
  expect("a save without the second place keeps it", !strcmp(s.clock.weather2Name, "Tokyo"));
  apply(s, R"({"clock":{"weather2Location":null}})");
  expect("null removes the second place", !s.clock.weather2Name[0] && s.clock.weather2Id == 0);
}

// The views of the alert map: Ukraine alone on a new panel and after an
// update; the enlarged region never changes the alert region.
void mapViews() {
  Settings s = fresh();
  const auto is = [&s](int views, bool kinds, int region) {
    return s.clock.miniMapViews == views && s.clock.miniMapKinds == kinds &&
           s.clock.miniMapRegion == region;
  };
  expect("the map shows Ukraine without signs by default", is(1, false, 0));
  apply(s, R"({"clock":{"miniScreens":16385}})");
  expect("settings from before the views keep the map as it was", is(1, false, 0));
  apply(s, R"({"clock":{"miniMap":{"views":2,"kinds":true,"region":22}}})");
  expect("the enlarged region is not the alert region",
         is(2, true, 22) && s.clock.miniAlertRegion == 31);
  for (const char* wrong : {R"({"views":0,"kinds":false,"region":0})",
                            R"({"views":4,"kinds":false,"region":0})",
                            R"({"views":1,"kinds":1,"region":0})",
                            R"({"views":1,"kinds":false,"region":7})",
                            R"({"views":1,"kinds":false,"region":-1})",
                            R"({"views":1,"kinds":false,"region":65558})",
                            R"({"views":1,"kinds":false})", "null", "[]", "3"})
    apply(s, (std::string(R"({"clock":{"miniMap":)") + wrong + "}}").c_str());
  expect("a wrong or partial object changes nothing", is(2, true, 22));
  apply(s, R"({"clock":{"miniMap":{"views":3,"kinds":false,"region":0}}})");
  expect("0 follows the alert region again", is(3, false, 0));
  // The occupied territory: off at first, kept by a save without it (an older
  // page or backup), and a wrong value changes nothing.
  expect("the occupied territory is off by default", !s.clock.miniMapOccupied);
  apply(s, R"({"clock":{"miniMap":{"views":1,"kinds":false,"region":0,"occupied":true}}})");
  expect("the occupied territory is switched on", s.clock.miniMapOccupied && is(1, false, 0));
  apply(s, R"({"clock":{"miniMap":{"views":2,"kinds":false,"region":0}}})");
  expect("a save without it keeps it", s.clock.miniMapOccupied && is(2, false, 0));
  apply(s, R"({"clock":{"miniMap":{"views":3,"kinds":true,"region":0,"occupied":1}}})");
  expect("a wrong value changes nothing", s.clock.miniMapOccupied && is(2, false, 0));
}

// The alert region and its district.
void alertPlace() {
  Settings s = fresh();
  apply(s, R"({"clock":{"miniAlertRegion":14,"miniDistrict":{"key":"district-1","name":"Район"}}})");
  expect("a region with its district is taken",
         s.clock.miniAlertRegion == 14 && !strcmp(s.clock.miniDistrictKey, "district-1"));
  apply(s, R"({"clock":{"miniAlertRegion":14}})");
  expect("the same region keeps the district", !strcmp(s.clock.miniDistrictKey, "district-1"));
  apply(s, R"({"clock":{"miniDistrict":{"key":"only-key"}}})");
  expect("half a district changes nothing", !strcmp(s.clock.miniDistrictKey, "district-1"));
  apply(s, R"({"clock":{"miniAlertRegion":22}})");
  expect("a new region without a district means the whole region",
         s.clock.miniAlertRegion == 22 && !s.clock.miniDistrictKey[0] && !s.clock.miniDistrictName[0]);
  apply(s, R"({"clock":{"miniAlertRegion":31,"miniAlerts":false,"miniOffAbroad":1}})");
  expect("alerts can be switched off for a place abroad",
         !s.clock.miniAlertsOn && s.clock.miniOffAbroad == 1 && s.clock.miniAlertRegion == 31);
}

// Clocks of other cities: a wrong clock or list changes nothing.
void otherClocks() {
  Settings s = fresh();
  apply(s, kFull);
  for (const char* bad : {R"([{"tz":"Asia/Tokyo","tzPosix":"JST-9"}])",                 // no label
                          R"([{"tz":"X","tzPosix":"not a rule","label":"X"}])",
                          R"([{"tz":"A","tzPosix":"JST-9","label":"A"},5])",
                          R"({"tz":"Asia/Tokyo","tzPosix":"JST-9","label":"T"})",       // not a list
                          R"([{"tz":"A","tzPosix":"JST-9","label":"A"},{"tz":"B","tzPosix":"JST-9","label":"B"},
                              {"tz":"C","tzPosix":"JST-9","label":"C"},{"tz":"D","tzPosix":"JST-9","label":"D"},
                              {"tz":"E","tzPosix":"JST-9","label":"E"}])"}) {       // five clocks
    const std::string json = std::string(R"({"clock":{"worldClocks":)") + bad + "}}";
    apply(s, json.c_str());
    expect(bad, !strcmp(s.clock.worldClocks[0].tz, "Europe/London") &&
                    !strcmp(s.clock.worldClocks[1].tz, "Asia/Kolkata"));
  }
  apply(s, R"({"clock":{"clock2":{"tz":"Asia/Tokyo","tzPosix":"wrong","label":"T"}}})");
  expect("a wrong second clock changes nothing", !strcmp(s.clock.clock2Posix, "JST-9"));
  apply(s, R"({"clock":{"worldClocks":[{"tz":"Pacific/Auckland",
              "tzPosix":"NZST-12NZDT,M9.5.0,M4.1.0/3","label":"ОКЛЕНД"}]}})");
  expect("a new list replaces the old one and switches the rest off",
         !strcmp(s.clock.worldClocks[0].tz, "Pacific/Auckland") && !s.clock.worldClocks[1].posix[0]);
  apply(s, R"({"clock":{"worldClocks":[],"clock2":{"tz":"","tzPosix":"","label":""}}})");
  expect("an empty list and an empty clock switch them off",
         !s.clock.worldClocks[0].posix[0] && !s.clock.clock2Posix[0]);
}

// Outage group, Shelly meter, SvitloBot and currency: checked as a whole.
void devices() {
  Settings s = fresh();
  apply(s, kFull);
  apply(s, R"({"clock":{"miniPower":{"operator":"../etc","group":"3.1"},
              "miniShelly":{"host":"example.com","type":1,"phase":2},
              "miniSvitlobot":{"mode":9,"offSec":180},
              "miniCurrency":{"source":9,"list":5}}})");
  expect("a wrong outage group changes nothing", !strcmp(s.clock.miniPowerOperator, "dtek-kyiv"));
  expect("a Shelly name that is no address changes nothing",
         !strcmp(s.clock.miniShellyHost, "192.168.1.50"));
#if USP_MINI_POWER
  expect("an unknown SvitloBot mode changes nothing", s.clock.miniSvitlobotMode == 1);
#endif
  expect("an unknown rate source changes nothing", s.clock.miniCurrencySource == 1);
  apply(s, R"({"clock":{"miniShelly":{"host":"192.168.1.51","type":1,"phase":3},
              "miniSvitlobot":{"mode":1,"offSec":30}}})");
  expect("a wrong Shelly phase refuses the whole object",
         !strcmp(s.clock.miniShellyHost, "192.168.1.50"));
#if USP_MINI_POWER
  expect("a too short SvitloBot delay is refused", s.clock.miniSvitlobotOffSec == 180);
#endif

  apply(s, R"({"clock":{"miniSvitlobot":{"mode":2,"offSec":60}}})");
#if USP_MINI_POWER
  expect("a save without the SvitloBot key keeps the key",
         s.clock.miniSvitlobotMode == 2 && !strcmp(s.clock.miniSvitlobotKey, "channel-key-1"));
#endif
  apply(s, R"({"clock":{"miniSvitlobot":{"mode":0,"offSec":60,"removeKey":true},
              "miniPower":{"operator":"","group":""},
              "miniShelly":{"host":"","type":0,"phase":0}}})");
#if USP_MINI_POWER
  expect("the key is removed only on request", !s.clock.miniSvitlobotKey[0]);
#endif
  expect("an empty group and an empty Shelly address switch them off",
         !s.clock.miniPowerOperator[0] && !s.clock.miniShellyHost[0]);
}

// Chernivtsi has the groups 1 to 12, every other operator two numbers.
void outageGroups() {
  const auto stored = [](const char* op, const char* group) {
    Settings s = fresh();
    apply(s, (std::string("{\"clock\":{\"miniPower\":{\"operator\":\"") + op +
              "\",\"group\":\"" + group + "\"}}}").c_str());
    return !strcmp(s.clock.miniPowerOperator, op) && !strcmp(s.clock.miniPowerGroup, group);
  };
  const char* const own = "chernivtsioblenergo";
  expect("Chernivtsi: 1 and 12 are taken", stored(own, "1") && stored(own, "12"));
  expect("Chernivtsi: 0, 13 and 1.1 are refused",
         !stored(own, "0") && !stored(own, "13") && !stored(own, "1.1"));
  expect("another operator: only a group with two numbers",
         stored("dtek-kem", "10.1") && !stored("dtek-kem", "10"));
}

// The page password: a stored password is what locks the page.
void pagePassword() {
  Settings s = fresh();
  apply(s, R"({"auth":{"enabled":false,"pass":"never-used-1"}})");
  expect("a password saved as switched off by old firmware does not lock",
         s.auth.pass.length() == 0);
  apply(s, R"({"auth":{"enabled":true}})");
  expect("\"enabled\" alone does not lock", s.auth.pass.length() == 0);
  apply(s, R"({"auth":{"user":"owner","pass":"page-pass-1"}})");
  expect("a password is stored", s.auth.user == "owner" && s.auth.pass == "page-pass-1");
  apply(s, R"({"auth":{"user":"owner","pass":"","enabled":false}})");
  expect("a blank password and \"enabled\": false keep the lock", s.auth.pass == "page-pass-1");
  apply(s, R"({"auth":{"user":""}})");
  expect("an empty user name becomes the default one", s.auth.user == "admin");
  const std::string longText(100, 'x');
  apply(s, (R"({"auth":{"user":")" + longText + R"(","pass":")" + longText + "\"}}").c_str());
  expect("too long names are cut to their limits",
         s.auth.user.length() == MAX_AUTH_USER_LEN - 1 && s.auth.pass.length() == MAX_AUTH_PASS_LEN - 1);
  apply(s, R"({"auth":{"removePass":true}})");
  expect("only \"removePass\" takes the password off", s.auth.pass.length() == 0);
}

// The settings file must agree with itself about the page password.
void pagePasswordInFile() {
  Settings s;
  expect("a file that claims a password but has none is refused",
         !boot(s, R"({"mode":"mini","auth":{"enabled":true,"user":"admin"}})") && s.apBlocked);
  expect("the same for \"passSet\"",
         !boot(s, R"({"mode":"mini","auth":{"passSet":true,"user":"admin"}})") && s.apBlocked);
  expect("a file of old firmware with a switched-off password is loaded",
         boot(s, R"({"mode":"mini","auth":{"enabled":false,"passSet":true,"pass":"never-used-1"}})"));
  expect("and the page stays open", s.auth.pass.length() == 0);
  expect("a file with a password is loaded",
         boot(s, R"({"mode":"mini","auth":{"enabled":true,"passSet":true,"pass":"page-pass-1"}})") &&
             s.auth.pass == "page-pass-1");
}

// The setup hotspot password: 8 to 63 characters or none.
void hotspotPassword() {
  Settings s = fresh();
  apply(s, R"({"apPass":"hotspot-pass"})");
  expect("a hotspot password is stored", s.apPass == "hotspot-pass" && !s.apBlocked);
  apply(s, R"({"apPass":"short"})");
  expect("a too short one keeps the old one", s.apPass == "hotspot-pass");
  apply(s, R"({"apPass":5})");
  expect("a number keeps the old one", s.apPass == "hotspot-pass" && !s.integrityFailed);
  apply(s, R"({"apSsid":""})");
  expect("an empty hotspot name becomes the default one", s.apSsid == "USP-mini-Setup");
  apply(s, R"({"apPass":""})");
  expect("an empty password opens the hotspot on request", s.apPass.length() == 0);

  expect("a file with a wrong hotspot password is loaded",
         boot(s, R"({"mode":"mini","apPass":"short"})"));
  expect("but the hotspot is not opened", s.apBlocked && has(text(s, false), "\"apPassSet\":true"));
  expect("and these settings are not saved", !saveSettings(s));
}

// The list of Wi-Fi networks.
void wifiList() {
  Settings s = fresh();
  apply(s, R"({"wifi":[{"ssid":"Home","pass":"home-pass-1"},{"ssid":"Garage","pass":"garage-pass"}]})");
  expect("two networks are stored", s.wifiCount == 2 && s.wifi[1].pass == "garage-pass");
  // The page never gets the passwords, so it sends blank ones back.
  apply(s, R"({"wifi":[{"ssid":"Garage","pass":""},{"ssid":"","pass":"x"},{"ssid":"Home"},
              {"ssid":"New","pass":""}]})");
  expect("a network without a name is skipped", s.wifiCount == 3);
  expect("a blank password keeps the one of the same network, in the new order",
         s.wifi[0].ssid == "Garage" && s.wifi[0].pass == "garage-pass" &&
             s.wifi[1].ssid == "Home" && s.wifi[1].pass == "home-pass-1");
  expect("a new network with a blank password is open", s.wifi[2].pass.length() == 0);
  apply(s, R"({"wifi":[{"ssid":"A"},{"ssid":"B"},{"ssid":"C"},{"ssid":"D"},{"ssid":"E"}]})");
  expect("no more networks than there is room for",
         s.wifiCount == MAX_WIFI_NETS && s.wifi[MAX_WIFI_NETS - 1].ssid == "D");
  apply(s, R"({"staSsid":"Old","staPass":"old-pass-1"})");
  expect("the old keys change only the first network",
         s.wifiCount == MAX_WIFI_NETS && s.wifi[0].ssid == "Old" && s.wifi[1].ssid == "B");
  apply(s, R"({"wifi":[]})");
  expect("an empty list removes every network", s.wifiCount == 0);
  expect("the file keeps the old keys for older firmware",
         has(text(s, true), "\"staSsid\":\"\""));
}

// The usual copy of one panel is restored on another one (issue 314): the
// look and the places move, the secrets of the receiving panel stay.
void movedToAnotherPanel() {
  Settings from = fresh(), to = fresh();
  apply(from, kFull);
  apply(to, R"({"apPass":"own-hotspot","auth":{"user":"me","pass":"own-page-pass"},
               "wifi":[{"ssid":"Office","pass":"office-pass"},{"ssid":"Home","pass":"own-home-pass"}]})");
#if USP_MINI_POWER
  apply(to, R"({"clock":{"miniSvitlobot":{"mode":1,"offSec":60,"key":"own-channel"}}})");
#endif
#if USP_MINI_MQTT
  apply(to, R"({"mqtt":{"host":"192.168.1.10","pass":"own-broker-pass"}})");
#endif
  expect("the usual copy is taken", apply(to, text(from, false).c_str()));
  expect("the place, the screens and the order move",
         to.clock.weatherId == from.clock.weatherId && to.clock.miniScreens == from.clock.miniScreens &&
             to.clock.miniScreenOrder == from.clock.miniScreenOrder);
  expect("so do the picture settings and the network name",
         to.rotation == 2 && to.backlightInverted && to.display.rGain == 90 && to.hostname == "kitchen");
  expect("the page and hotspot passwords stay",
         to.auth.pass == "own-page-pass" && to.apPass == "own-hotspot");
#if USP_MINI_POWER
  expect("the SvitloBot key stays", !strcmp(to.clock.miniSvitlobotKey, "own-channel"));
#endif
#if USP_MINI_MQTT
  expect("the MQTT password stays", !strcmp(to.mqtt.pass, "own-broker-pass"));
#endif
  // The list of networks is replaced as a whole. A network that only the
  // receiving panel knew is gone (docs/MOVE_SETTINGS.md).
  expect("a network that both know keeps the password of the receiving panel",
         to.wifiCount == 2 && to.wifi[0].ssid == "Home" && to.wifi[0].pass == "own-home-pass");
  expect("a network that is new here has no password",
         to.wifi[1].ssid == "Garage" && !to.wifi[1].pass.length());
}

// `count` times the letter `one`, as text for a setting at its limit.
std::string many(size_t count, char one) { return std::string(count, one); }

// A full copy with the long texts at their limits can be loaded back: the
// panel takes at most 8,192 bytes (kMaxSettingsBytes in src/WebPortal.cpp).
void largestFullCopy() {
  Settings s = fresh();
  apply(s, kFull);
  JsonDocument doc;
  for (int i = 0; i < MAX_WIFI_NETS; ++i) {
    JsonObject net = doc["wifi"].add<JsonObject>();
    net["ssid"] = many(31, 'W') + char('0' + i);
    net["pass"] = many(63, 'p');
  }
  doc["hostname"] = many(32, 'h');
  doc["apSsid"] = many(32, 'a');
  doc["apPass"] = many(63, 'p');
  doc["auth"]["pass"] = many(63, 'p');
#if USP_MINI_EVENTS
  std::string events;
  for (int i = 0; i < 8; ++i) events += "2027-01-05 18:30 n 30 " + many(40, 'e') + "\n";
  doc["clock"]["miniEvents"] = events;
#endif
#if USP_MINI_WORLD_CLOCK
  for (int i = 0; i < 4; ++i) {
    JsonObject zone = doc["clock"]["worldClocks"].add<JsonObject>();
    zone["tz"] = many(40, 'Z');
    zone["tzPosix"] = "GMT0BST,M3.5.0/1,M10.5.0";
    zone["label"] = many(36, 'L');
  }
#endif
#if USP_MINI_MQTT
  JsonObject mqtt = doc["mqtt"].to<JsonObject>();
  mqtt["host"] = "192.168.100.100";
  mqtt["user"] = many(uspmini::kMqttUserSize - 1, 'u');
  mqtt["pass"] = many(uspmini::kMqttPassSize - 1, 'p');
  mqtt["topic"] = many(uspmini::kMqttTopicSize - 1, 't');
#endif
  std::string json;
  serializeJson(doc, json);
  expect("the long texts are taken", apply(s, json.c_str()) && s.wifiCount == MAX_WIFI_NETS);
  expect("and kept whole", s.auth.pass.length() == 63);
#if USP_MINI_EVENTS
  expect("the events too", s.clock.miniEvents.length() > 450);
#endif
  const std::string full = text(s, true);
  std::printf("  the largest full copy here: %zu bytes\n", full.size());
  expect("a large full copy fits into the 8,192 bytes that the panel takes", full.size() <= 8192);
  Settings back = fresh();
  expect("and gives the same settings back", apply(back, full.c_str()) && text(back, true) == full);
}

// The light sensor and the sun schedule never set the brightness together.
void brightnessSource() {
  Settings s = fresh();
  apply(s, R"({"autoBrightness":true})");
  apply(s, R"({"clock":{"sunEnabled":true}})");
  expect("switching the sun schedule on switches the light sensor off",
         s.clock.sunEnabled && !s.autoBrightness);
  apply(s, R"({"autoBrightness":true})");
  expect("switching the light sensor on switches the sun schedule off",
         s.autoBrightness && !s.clock.sunEnabled);
  apply(s, R"({"autoBrightness":true,"clock":{"sunEnabled":true}})");
  expect("both at once: the sun schedule wins", s.clock.sunEnabled && !s.autoBrightness);
}

// Saving: the file holds everything, and a failed save keeps the old file.
void saving() {
  Settings s;
  expect("a small file is loaded", boot(s, R"({"hostname":"kitchen","mode":"mini"})"));
  const std::string before = LittleFS.files["/config.json"];
  Settings changed = s;
  apply(changed, kFull);

  LittleFS.writeLimit = 200;   // the disk is full after 200 bytes
  expect("a save on a full disk fails", !saveSettings(changed));
  expect("the old file is untouched", LittleFS.files["/config.json"] == before);
  expect("no half-written file is left", !LittleFS.exists("/config.json.tmp"));
  LittleFS.writeLimit = SIZE_MAX;

  LittleFS.renameWorks = false;   // the new file cannot replace the old one
  expect("a save that cannot replace the file fails", !saveSettings(changed));
  expect("the old file is still untouched",
         LittleFS.files["/config.json"] == before && !LittleFS.exists("/config.json.tmp"));
  LittleFS.renameWorks = true;

  expect("a save works", saveSettings(changed));
  expect("the file holds the settings with the secrets",
         LittleFS.files["/config.json"] == text(changed, true) &&
             !LittleFS.exists("/config.json.tmp"));
  Settings again;
  expect("the saved file is loaded", loadSettings(again));
  expect("what was saved is what is loaded", text(again, true) == text(changed, true));
}

#if USP_MINI_ALERT_RELAY
// A deleted key of the own alert server is gone from the settings file too,
// so it does not come back after a restart.
void relayKeyRemoved() {
  const char kKey[] = "0123456789abcdefghijklmnopqrstuv";
  LittleFS = HostFs();
  Settings s = fresh();
  apply(s, R"({"alertRelay":{"enabled":true,"host":"192.168.1.10","key":"0123456789abcdefghijklmnopqrstuv"}})");
  expect("the relay key is in the full copy", saveSettings(s) && has(text(s, true), kKey));
  apply(s, R"({"alertRelay":{"removeKey":true}})");
  Settings again;
  expect("the file is saved and loaded without the relay key",
         saveSettings(s) && !has(LittleFS.files["/config.json"], kKey) && loadSettings(again));
  expect("after a restart there is no key and the relay is off",
         !has(text(again, true), kKey) && !again.alertRelay.enabled() && !again.alertRelay.get()->key[0]);
}
#endif

// Start with a file system in the state `prepare` leaves it in.
// Gives the result of loadSettings(); `mounted` says whether the volume opened.
template <class Prepare>
bool start(Settings& s, bool& mounted, Prepare prepare) {
  LittleFS = HostFs();
  ESP = HostEsp();
  prepare();
  mounted = settingsBegin();
  return loadSettings(s);
}

// A broken or missing settings file never brings a new, open panel.
void brokenFile() {
  Settings s;
  for (const char* file : {"", "{\"hostname\":\"kit", "[1,2]", "\"text\"", "null"}) {
    expect(file, !boot(s, file) && s.integrityFailed && s.apBlocked);
    expect("nothing is formatted", LittleFS.formats == 0);
  }
  expect("a lost settings file on our volume blocks the panel",
         !boot(s, nullptr) && s.integrityFailed && s.apBlocked && LittleFS.formats == 0);
  expect("the blocked panel keeps the hotspot closed", has(text(s, false), "\"apPassSet\":true"));
}

// The file system is formatted only when it is provably a first install.
void firstInstall() {
  Settings s;
  bool mounted = false;
  expect("an empty volume: first install", start(s, mounted, [] {}) && mounted);
  expect("it is formatted once and gets the default settings",
         LittleFS.formats == 1 && LittleFS.files["/config.json"] == text(fresh(), true) &&
             LittleFS.exists("/usp-mini"));
  expect("a new panel has no news of an update",
         uspmini::readNews(LittleFS, FW_VERSION) == uspmini::News::None);
  expect("the next start loads them without formatting",
         settingsBegin() && loadSettings(s) && LittleFS.formats == 1 && !s.apBlocked);

  expect("blank flash: first install",
         start(s, mounted, [] { LittleFS.mounts = false; }) && mounted && LittleFS.formats == 1);
  expect("a damaged volume of ours is left alone",
         !start(s, mounted, [] { LittleFS.mounts = false; ESP.volumeHeader = true; }) &&
             !mounted && LittleFS.formats == 0 && s.apBlocked);
  expect("flash that cannot be read is left alone",
         !start(s, mounted, [] { LittleFS.mounts = false; ESP.flashReads = false; }) &&
             !mounted && LittleFS.formats == 0 && s.apBlocked);
  expect("a first install that cannot save its settings blocks the panel",
         !start(s, mounted, [] { LittleFS.writeLimit = 100; }) && s.apBlocked &&
             !LittleFS.exists("/config.json"));
}

// Put a network into the chip's own memory, as our loader does.
void leaveInChip(const std::string& name, const std::string& password) {
  hostChipWifi = {};
  memcpy(hostChipWifi.ssid, name.data(), name.size());
  memcpy(hostChipWifi.password, password.data(), password.size());
}

// The chip cannot be read at the first start: its network must not be lost.
void wifiFromChipReadError() {
  Settings s;
  bool mounted = false;
  const auto firstStart = [&] {
    leaveInChip("Home", "home-pass-1");
    hostChipWifiBadReads = 1;
    return start(s, mounted, [] {}) && s.wifiCount == 0 && !s.apBlocked && hostChipWifi.ssid[0] == 'H';
  };
  const auto nextStart = [&] { return settingsBegin() && loadSettings(s); };
  const auto waits = [] { return has(LittleFS.files["/config.json"], "chipWifiWaits"); };

  expect("a failed first read keeps the network in the chip", firstStart() && waits());
  expect("the second start takes it and clears the chip",
         nextStart() && s.wifiCount == 1 && s.wifi[0].pass == "home-pass-1" && !hostChipWifi.ssid[0] && !waits());
  expect("the third start has it from the settings", nextStart() && s.wifiCount == 1);

  firstStart();
  hostChipWifiBadReads = 1;
  expect("a second failed read keeps it as well", nextStart() && !s.wifiCount && hostChipWifi.ssid[0] == 'H' && waits());

  firstStart();
  LittleFS.writeLimit = 100;
  expect("settings that cannot be saved: joined now, the chip keeps it",
         nextStart() && s.wifiCount == 1 && hostChipWifi.ssid[0] == 'H' && waits());
  LittleFS.writeLimit = SIZE_MAX;
  expect("and the next start finishes it", nextStart() && s.wifiCount == 1 && !hostChipWifi.ssid[0] && !waits());

  firstStart();
  s.wifiCount = 1;
  s.wifi[0].ssid = "Typed";
  expect("a network entered by the owner wins",
         saveSettings(s) && nextStart() && s.wifi[0].ssid == "Typed" && !hostChipWifi.ssid[0] && !waits());

  firstStart();
  expect("after a reset nothing is taken from the chip",
         factoryReset(s) && nextStart() && s.wifiCount == 0 && !hostChipWifi.ssid[0] && !waits());
  leaveInChip("", "");
}

// The home Wi-Fi that a loader left in the chip (ChipWifi.h).
void wifiFromChip() {
  Settings s;
  bool mounted = false;
  const auto taken = [&](const std::string& name, const std::string& password) {
    leaveInChip(name, password);
    return start(s, mounted, [] {}) && s.wifiCount == 1 && s.wifi[0].ssid == name.c_str() &&
           s.wifi[0].pass == password.c_str() && !hostChipWifi.ssid[0] && !hostChipWifi.password[0];
  };
  expect("the first start takes the network and clears the chip", taken("Home", "home-pass-1"));
  expect("it is saved: the next start has it",
         settingsBegin() && loadSettings(s) && s.wifiCount == 1 && s.wifi[0].pass == "home-pass-1");
  expect("an open network", taken("Cafe", ""));
  expect("the longest name and password", taken(std::string(32, 'n'), std::string(64, 'p')));

  leaveInChip("Other", "other-pass");
  expect("a panel with settings keeps its own networks and clears the chip",
         boot(s, kFull) && s.wifiCount == 2 && s.wifi[0].ssid == "Home" && !hostChipWifi.ssid[0]);
  expect("after a reset no network comes back",
         factoryReset(s) && loadSettings(s) && s.wifiCount == 0);

  leaveInChip("Home", "home-pass-1");
  hostChipWifiFails = true;
  expect("the chip cannot be cleared: the panel starts all the same",
         start(s, mounted, [] {}) && s.wifiCount == 1 && hostChipWifi.ssid[0] == 'H');
  hostChipWifiFails = false;
  expect("the next start clears it", settingsBegin() && loadSettings(s) && !hostChipWifi.ssid[0]);

  leaveInChip("Home", "home-pass-1");
  expect("settings that cannot be saved leave the chip as it was",
         !start(s, mounted, [] { LittleFS.writeLimit = 100; }) && s.apBlocked &&
             hostChipWifi.ssid[0] == 'H');
  leaveInChip("", "");
}

}  // namespace

// Screens that a build can leave out: the home server screen (bit 32768,
// USP_MINI_WIDGETS), the Formula 1 screen (bit 4096, USP_MINI_SPORTS) and
// the SvitloBot screen (bit 256, USP_MINI_POWER). The settings file keeps
// them chosen in every build; only the running panel skips what it lacks,
// and shows the clock when nothing is left.
// tests/test_settings_reduced.cpp runs these checks with all three flags at 0.
constexpr uint16_t kOptional =
    uspmini::kWidgetsPageMask | uspmini::kSportsPageMask | uspmini::kSvitlobotPageMask;
// What the running panel keeps of `kOptional` in this build.
constexpr uint16_t kOptionalShown =
    (USP_MINI_WIDGETS ? uspmini::kWidgetsPageMask : 0) |
    (USP_MINI_SPORTS ? uspmini::kSportsPageMask : 0) |
    (USP_MINI_POWER ? uspmini::kSvitlobotPageMask : 0);
// Clock, power, SvitloBot, Formula 1, home server (37129); first Formula 1,
// then the home server, then SvitloBot (the diagnostics screen, 13, is last
// and switched off).
const char* const kChosen = R"({"brightness":70,"clock":{"miniScreens":37129,
    "miniScreenOrder":[12,15,8,0,11,1,10,3,5,6,7,4,9,13]}})";

// True when `s` has the screens and the whole order of kChosen.
bool hasChosen(const Settings& s) {
  // The order of kChosen, then the screens it does not name.
  constexpr uspmini::ScreenOrder kChosenOrder = {{12,15,8,0,11,1,10,3,5,6,7,4,9,13,2,14,16,17}};
  return s.clock.miniScreens == 37129 && s.clock.miniScreenOrder == kChosenOrder;
}

// Chosen screens survive a file, a save of something else and a restart.
void optionalScreensKept() {
  Settings a = fresh();
  apply(a, kChosen);
  Settings b;
  expect("a file with optional screens is loaded", boot(b, text(a, true).c_str()));
  apply(b, R"({"brightness":40})");   // a save of something else
  expect("the other save takes effect", b.brightness == 40);
  expect("optional screens stay chosen, in their places", hasChosen(b));
  Settings c;
  expect("the file of the other save is loaded", boot(c, text(b, true).c_str()));
  expect("after a restart they are the same",
         hasChosen(c) && c.clock.miniScreenOrder == a.clock.miniScreenOrder);
  expect("the running panel shows only the screens this build has",
         uspmini::visibleScreens(c.clock.miniScreens) ==
             ((37129 & ~kOptional) | kOptionalShown));
}

// Only screens this build lacks, unknown and retired bits.
void optionalScreensOnly() {
  Settings s = fresh();
  // Home server, Formula 1 and SvitloBot only.
  apply(s, R"({"clock":{"miniScreens":37120}})");
  expect("only optional screens are kept in the file", s.clock.miniScreens == 37120);
  expect("a build without them shows the clock",
         uspmini::visibleScreens(s.clock.miniScreens) ==
             (kOptionalShown ? kOptionalShown : uspmini::kTimePageMask));
  apply(s, R"({"clock":{"miniScreens":5}})");   // 4 retired, clock
  expect("a retired bit is dropped", s.clock.miniScreens == 1);
  apply(s, R"({"clock":{"miniScreens":4}})");   // nothing known
  expect("with no known screen the clock is kept", s.clock.miniScreens == 1);
  // The alert map (16384) is kept by every build, for an update to an Ultra
  // build that shows it.
  apply(s, R"({"clock":{"miniScreens":16385}})");
  expect("the alert map stays chosen in the file", s.clock.miniScreens == 16385);
  expect("only a build with the alert map shows it",
         uspmini::visibleScreens(s.clock.miniScreens) == (USP_MINI_ALERT_MAP ? 16385 : 1));
  uspmini::Page page;   // "show now" (/api/screen) asks by these names
  expect("show now finds the alert map only when it is built",
         uspmini::pageByName("map", page) == bool(USP_MINI_ALERT_MAP));
  expect("show now finds the home server screen only when it is built",
         uspmini::pageByName("widgets", page) == bool(USP_MINI_WIDGETS));
  expect("show now finds the SvitloBot screen only when it is built",
         uspmini::pageByName("svitlobot", page) == bool(USP_MINI_POWER));
  expect("show now finds the Formula 1 screen only when it is built",
         uspmini::pageByName("sports", page) == bool(USP_MINI_SPORTS));
}

// An order saved by older firmware gets the diagnostics, sports, home
// server, PC and alert map screens at its end, in this order.
void olderOrder() {
  Settings old;
  expect("a file of older firmware is loaded",
         boot(old, R"({"clock":{"miniScreens":3,
                        "miniScreenOrder":[1,0,11,10,3,5,6,7,4,8,9]}})"));
  expect("an older order gets the added screens at its end",
         old.clock.miniScreenOrder ==
             uspmini::ScreenOrder{{1,0,11,10,3,5,6,7,4,8,9,13,12,15,2,14,16,17}});
  expect("an older choice of screens is kept", old.clock.miniScreens == 3);
}

// "miniScreenList" names every screen and counts more than the older
// settings, which the panel still writes for older firmware.
void screenList() {
  Settings s = fresh();
  apply(s, R"({"clock":{"miniScreens":3,"miniScreenList":"power:30,own1,-time,weather",
      "miniOwn":[{"on":false,"at":2,"layout":"A|c30"},{"on":false,"at":17,"layout":""}]}})");
  const uspmini::ScreenMask chosen =
      uspmini::kPowerPageMask | uspmini::kWeatherPageMask | uspmini::kOwn1PageMask;
  expect("the list counts", s.clock.miniScreens == chosen && s.clock.miniScreenOrder.ids[0] == 3 &&
                                s.clock.miniScreenOrder.ids[1] == 16 && s.clock.miniScreenPlan.seconds[3] == 30);
  JsonDocument file;
  deserializeJson(file, text(s, true));
  Settings again;
  expect("it is saved and read", boot(again, text(s, true).c_str()) && again.clock.miniScreens == chosen &&
                                     again.clock.miniScreenOrder == s.clock.miniScreenOrder);
  // Older firmware reads the file without the list and saves it that way.
  file["clock"].remove("miniScreenList");
  std::string older;
  serializeJson(file, older);
  Settings back;
  expect("back from older firmware", boot(back, older.c_str()) &&
         (back.clock.miniScreens & ~uspmini::kOwnPageMask) == (chosen & ~uspmini::kOwnPageMask) &&
         (!USP_MINI_OWN_SCREENS || (back.clock.miniScreens == chosen &&
                                    back.clock.miniScreenOrder == s.clock.miniScreenOrder)));
  expect("with its own time", back.clock.miniScreenPlan.seconds[3] == (USP_MINI_SMART_ROTATION ? 30 : 0));
  // A program that changes one older setting changes only that.
  apply(s, R"({"clock":{"miniScreens":1}})");
  expect("the older setting alone works", s.clock.miniScreens == (uspmini::kTimePageMask | uspmini::kOwn1PageMask) &&
                                              s.clock.miniScreenOrder == again.clock.miniScreenOrder);
  apply(s, R"({"clock":{"miniScreenList":"weather,weather"}})");
  expect("a wrong list changes nothing", s.clock.miniScreenOrder == again.clock.miniScreenOrder);
}

// Only own screens are on. The older "miniScreens" is 0 then, and a save of
// something else by the settings page, which sends it back, adds no clock.
void onlyOwnScreens() {
#if USP_MINI_OWN_SCREENS
  const struct { const char* list; uspmini::ScreenMask on; } cases[] = {
      {"own1", uspmini::kOwn1PageMask}, {"own2:30", uspmini::kOwn2PageMask}};
  for (const auto& one : cases) {
    Settings s = fresh();
    apply(s, R"({"clock":{"miniOwn":[{"on":false,"at":0,"layout":"A|c30"},
                                     {"on":false,"at":1,"layout":"B|c30"}]}})");
    apply(s, (std::string(R"({"clock":{"miniScreenList":")") + one.list + "\"}}").c_str());
    expect("only an own screen is on", s.clock.miniScreens == one.on);
    JsonDocument page;   // the older settings as the panel gives them
    deserializeJson(page, text(s, false));
    page["clock"].remove("miniScreenList");
    page["brightness"] = 41;
    std::string older;
    serializeJson(page, older);
    expect("the older settings say 0", page["clock"]["miniScreens"] == 0);
    expect("sent back, they add no screen", apply(s, older.c_str()) && s.brightness == 41 &&
                                                s.clock.miniScreens == one.on);
    apply(s, R"({"clock":{"miniScreens":0}})");
    expect("nor does the number alone", s.clock.miniScreens == one.on);
    apply(s, R"({"clock":{"miniScreens":0,"miniOwn":[{"on":false,"at":0,"layout":"A|c30"},
                                                     {"on":false,"at":1,"layout":"B|c30"}]}})");
    expect("the last screen off: the clock", s.clock.miniScreens == uspmini::kTimePageMask);
  }
  Settings s = fresh();
  apply(s, R"({"clock":{"miniScreenList":"own1"}})");
  expect("an own screen not built yet: the clock too",
         s.clock.builtScreens() == uspmini::kTimePageMask);
#endif
}

// One step of the file handed between two builds (tools/run_host_tests.py
// runs: full build "write", reduced build "resave", full build "check").
// write: take kChosen, check it, save it to `path`; resave: load it, save
// a brightness of 40, write it back; check: load it, both changes must be
// there. Every step checks the brightness, the screens and the whole order;
// a file that could not be written fails the step.
bool fileStep(const std::string& step, const char* path) {
  Settings s;
  int brightness = 40;   // what "resave" and "check" expect
  if (step == "write") {
    s = fresh();
    apply(s, kChosen);
    brightness = 70;
  } else {
    std::ifstream in(path);
    const std::string file((std::istreambuf_iterator<char>(in)), {});
    expect("the handed file is loaded", boot(s, file.c_str()));
    if (step == "resave") apply(s, R"({"brightness":40})");
  }
  expect("the brightness of this step is there", s.brightness == brightness);
  expect("the chosen screens and their places are there", hasChosen(s));
  if (step != "check") {
    std::ofstream out(path);
    out << text(s, true);
    out.close();
    expect("the handed file is written", bool(out));
  }
  return !failed;
}

static void remoteSensor() {
  Settings s = fresh();
#if USP_MINI_AIDA64
  expect("off by default", !s.aida64.enabled && s.aida64.port == 8080);
  // Settings saved by a firmware without the screen have no "aida64"
  // object: after the update the panel must not read any PC.
  apply(s, R"({"brightness":150,"clock":{"miniRotateSec":30}})");
  expect("old settings keep it off", !s.aida64.enabled && !s.aida64.host[0]);
  expect("old settings save it off", has(text(s, false), "\"aida64\":{\"enabled\":false"));
  apply(s, R"({"aida64":{"enabled":true}})");
  expect("host required", !s.aida64.enabled);
  apply(s, R"({"aida64":{"host":"192.168.1.10","port":65535}})");
  for (auto bad : {"null", "[]", R"({"enabled":1})", R"({"enabled":true,"host":"1.2.3"})",
                   R"({"enabled":true,"host":"1.2.3.4\u0000x"})", R"({"host":"01.2.3.4"})",
                   R"({"host":"127.0.0.1"})", R"({"host":"224.1.1.1"})", R"({"host":"1.2.3.256"})",
                   R"({"enabled":true,"port":0})", R"({"port":"80"})", R"({"port":65536})"}) {
    JsonDocument doc;
    expect("invalid endpoint rejected", !deserializeJson(doc, bad) && !s.aida64.apply(doc.as<JsonVariantConst>()));
    expect("no partial update", !s.aida64.enabled && s.aida64.port == 65535 &&
           !strcmp(s.aida64.host, "192.168.1.10"));
  }
  expect("rotation defaults on", s.aida64.inRotation);
  expect("default limits", s.aida64.limits.warn[uspmini::kAidaLimitCpu] == 70 &&
         s.aida64.limits.high[uspmini::kAidaLimitDrive] == 70);
  apply(s, R"({"aida64":{"limits":{"cpu":[60,95],"load":[50,100]}}})");
  expect("limits applied, others kept", s.aida64.limits.warn[uspmini::kAidaLimitCpu] == 60 &&
         s.aida64.limits.high[uspmini::kAidaLimitCpu] == 95 &&
         s.aida64.limits.high[uspmini::kAidaLimitLoad] == 100 &&
         s.aida64.limits.warn[uspmini::kAidaLimitGpu] == 75);
  for (auto bad : {R"({"limits":[]})", R"({"limits":{"cpu":[60]}})", R"({"limits":{"cpu":[95,60]}})",
                   R"({"limits":{"cpu":[0,60]}})", R"({"limits":{"load":[50,101]}})",
                   R"({"limits":{"gpu":[70,151]}})", R"({"limits":{"drive":["50",60]}})",
                   R"({"limits":{"drive":[50.5,60]}})", R"({"port":8081,"limits":{"gpu":[80,80]}})"}) {
    JsonDocument doc;
    expect("invalid limits rejected", !deserializeJson(doc, bad) && !s.aida64.apply(doc.as<JsonVariantConst>()));
    expect("limits unchanged", s.aida64.limits.warn[uspmini::kAidaLimitCpu] == 60 &&
           s.aida64.limits.warn[uspmini::kAidaLimitGpu] == 75 && s.aida64.port == 65535);
  }
  expect("limits saved", has(text(s, false), R"("limits":{"load":[50,100],"cpu":[60,95],"gpu":[75,88],"drive":[55,70]})"));
  apply(s, R"({"aida64":{"enabled":true,"inRotation":false}})");
  Settings copy = fresh();
  apply(copy, text(s, true).c_str());
  apply(copy, "{}");
  expect("rotation survives save and partial update", !copy.aida64.inRotation);
  expect("priority screen off by default", !copy.aida64.priority);
  apply(copy, R"({"aida64":{"priority":true}})");
  expect("priority screen on, the rest kept", copy.aida64.priority && copy.aida64.enabled &&
         !copy.aida64.inRotation);
  expect("priority screen saved", has(text(copy, false), "\"priority\":true"));
  {
    JsonDocument doc;
    expect("priority must be true or false", !deserializeJson(doc, R"({"priority":1})") &&
           !copy.aida64.apply(doc.as<JsonVariantConst>()) && copy.aida64.priority);
  }
  expect("large temperature off by default", !copy.aida64.largeTemperature);
  apply(copy, R"({"aida64":{"largeTemperature":true}})");
  expect("large temperature on, the rest kept", copy.aida64.largeTemperature &&
         copy.aida64.priority && copy.aida64.enabled);
  expect("large temperature saved", has(text(copy, false), "\"largeTemperature\":true"));
  {
    JsonDocument doc;
    expect("large temperature must be true or false",
           !deserializeJson(doc, R"({"largeTemperature":1})") &&
           !copy.aida64.apply(doc.as<JsonVariantConst>()) && copy.aida64.largeTemperature);
  }
  expect("endpoint survives save and partial update", copy.aida64.enabled &&
         !strcmp(copy.aida64.host, "192.168.1.10") && copy.aida64.port == 65535);
  apply(copy, R"({"aida64":{"host":"","enabled":false}})");
  expect("clear endpoint", !copy.aida64.enabled && !copy.aida64.host[0]);
#else
  expect("feature omitted", !has(text(s, false), "\"aida64\""));
#endif
}

int main(int argc, char** argv) {
  if (argc == 3) return fileStep(argv[1], argv[2]) ? 0 : 1;
  defaults();
  remoteSensor();
  roundTrip();
  rotationWishes();
  ownScreens();
  optionalScreensKept();
  optionalScreensOnly();
  olderOrder();
  screenList();
  onlyOwnScreens();
  retiredStatistics();
  sportsViews();
  ownEvents();
  ownMeds();
  dotsTakenAway();
  dotsOfOlderVersions();
  dotsOfOlderVersionsOtherScreens();
  fuelAverageChoice();
  secrets();
  mqttSettings();
  oldFirmwareFile();
  ownFile();
  wrongNumbers();
  colours();
  themes();
  energySaving();
  wrongKinds();
  places();
  mapViews();
  alertPlace();
  otherClocks();
  devices();
  outageGroups();
  pagePassword();
  pagePasswordInFile();
  hotspotPassword();
  wifiList();
  movedToAnotherPanel();
  largestFullCopy();
  brightnessSource();
  saving();
#if USP_MINI_ALERT_RELAY
  relayKeyRemoved();
#endif
  brokenFile();
  firstInstall();
  wifiFromChip();
  wifiFromChipReadError();
  if (failed) {
    std::printf("%d check(s) failed\n", failed);
    return 1;
  }
  std::printf("settings: all checks passed\n");
  return 0;
}
