// The screens of the panel for the screen picture test
// (tests/test_screens.py builds and runs this program).
//
// The real screen code (src/MiniMode.cpp, src/Gfx.cpp and the fonts) draws
// on the stand-in panel (tests/host_screen/Arduino_GFX_Library.h), with the
// stand-in clock and services (tests/host_screen/fake_world.h). Each case
// below is one picture, written to <folder>/<case>.ppm.
//
// A case draws its screen as the panel does: at 14:25:00 and a minute later,
// when only the changed parts are drawn again. The second picture is the
// one written. Then the whole screen is drawn again at the same moment: it
// must give the same picture, otherwise a part drawn again left something
// old on the screen or missed a change (then <case>.repaint.ppm is written
// too, and the program fails).
//
// The start-up, setup and fault screens (src/Gfx.cpp) are drawn once each:
// the firmware draws them whole.
//
// Nothing may be drawn outside the screen: the panel would cut it off.
//
// When all cases are drawn, an air alert also begins and ends over each of
// them (checkAlertOverCases), and the values change while the alert frame is
// on (checkAlertFrames).
//
// Usage: screen_cases <folder> [case ...]   (all cases when none is named)
//        screen_cases --live   one running panel (host_screen/live_panel.h)
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

#include <Arduino_GFX_Library.h>
#include <LittleFS.h>

#include "Gfx.h"
#include "MiniMode.h"
#include "MiniOblastOutline.h"
#include "MiniPixelShift.h"
#include "MiniPowerLayout.h"
#include "MiniStatusDots.h"
#include "MiniTheme.h"
#include "MiniWeatherMotion.h"
#include "Net.h"   // netIPv4()
#include "fake_world.h"
#include "live_panel.h"
#include "picture.h"
#include "MiniAida64Display.h"
#if USP_SQUARE_SCREEN
#include <esp_heap_caps.h>
#include "fake_input.h"
#endif
#if USP_ROUND_SCREEN
#include <esp_heap_caps.h>
#include "FrameCanvas.h"
#endif

namespace uspmini {
static Aida64Sample pc;
bool aida64Fresh() { return pc.valid != 0; }
const Aida64FpsHistory* aida64FpsHistory() {
  static Aida64FpsHistory history;
  history.clear();
  Aida64Sample point = pc;
  for (unsigned i = 0; i < 60; ++i) {
    point.values[7] = 3000 + (i % 13) * 300;
    history.update(i * 1000, point);
  }
  return &history;
}
bool aida64Snapshot(Aida64Sample& out) {
  out = pc;
  return aida64Fresh();
}
}  // namespace uspmini

namespace {

using namespace uspmini;

// ---- helpers for the cases ----------------------------------------------
/** Move the clock of the world and the panel's millis() by `seconds`
 *  (back in time when negative). */
void wait(int seconds) {
  world.now += seconds;
  hostMillis += 1000L * seconds;   // a negative step wraps round, as it should
}

/** Only `screens` (uspmini page bits) in the rotation, in language `lang`. */
void show(Settings& s, uint16_t screens, const char* lang = "uk") {
  s.clock.miniScreens = screens;
  s.clock.lang = lang;
}

/** The weather screen with a moving picture for the weather code `code`. */
void movingWeather(Settings& s, uint8_t code) {
  show(s, kWeatherPageMask);
  s.clock.miniWeatherMotion = true;
  world.weather.code = code;
}

/** The large clock on flip cards in time format `format` (0..2). */
void flipClock(Settings& s, uint8_t format) {
  s.clock.miniClockFace = uint8_t(ClockFace::Flip);
  s.clock.miniTimeFormat = format;
}

/** One view of the sports screen (src/MiniSportsTables.h). */
void showSports(Settings& s, SportsView view, const char* lang = "uk") {
  show(s, kSportsPageMask, lang);
  s.clock.miniSportsViews = sportsViewBit(view);
}

/** The events view of the sports screen with the owner's `list`
 *  (src/MiniEvents.h) and nothing from a home server. */
void showEvents(Settings& s, const char* list, const char* lang = "uk") {
  showSports(s, SportsView::Events, lang);
  s.clock.miniEvents = list;
  g_miniMode.dropHomeEvents();
}
/** The medicines view of the sports screen (src/MiniMeds.h) with no answer
 *  saved yet. The panel's time is 16.12, a Wednesday, 14:26. */
void showMeds(Settings& s, const char* list, const char* lang = "uk") {
  showSports(s, SportsView::Meds, lang);
  s.clock.miniMeds = list;
  g_miniMode.clearDoses();
}
constexpr uint32_t kMedsDay = 20803u * 1440;   // 16.12.2026 in minutes since 1970
const char* const kMeds =
    "1111111 2026-12-01 00:00 ---------- 08:00,14:20,20:00 Вітамін D|1 таблетка\n"
    "0010000 2026-12-01 00:00 ---------- 21:30 Омега-3 дуже довга назва|10 капсул після їжі\n"
    "1101111 2026-12-01 00:00 ---------- 15:00 Не сьогодні|1\n";
// Due with the second drawing of a case, a minute after the first one.
const char* const kMedsDue =
    "1111111 2026-12-01 00:00 ---------- 14:26 Вітамін D|1 таблетка\n"
    "1111111 2026-12-01 00:00 ---------- 14:26 ЛЕВОТИРОКСИН НАТРІЮ ШЩЮ|1,5 таблетки за 30 хв до їжі\n"
    "1111111 2026-12-01 00:00 ---------- 14:26 Омега-3|ЩОДЕННО ДВІ ШТУКИ ПО 100\n";

const char* const kEvents =
    "2026-12-16 18:30 n 30 Стоматолог, кабінет 12\n"
    "2026-12-17 --:-- w 0 Вивезення сміття\n"
    "2026-12-19 10:00 n 60 Батьківські збори\n";

/** The owner's first screen (src/MiniOwnScreen.h), pinned. */
void ownScreen(Settings& s, const char* layout, const char* lang = "uk") {
  show(s, kTimePageMask, lang);
  s.clock.miniOwn[0].layout = layout;
  s.clock.miniScreens |= kOwn1PageMask;
  s.clock.miniScreenPlan.pinned = uint8_t(Page::Own1);
}

/** A running timer: `minutes` of work, `rounds` of them, breaks of 5. */
void timer(MiniMode& m, uint8_t minutes, uint8_t rounds = 1) {
  TimerPlan plan;
  plan.work = minutes;
  plan.rounds = rounds;
  m.startTimer(plan);
}

/** The home server screen with the values `json` (src/MiniWidget.h),
 *  sent just before the first drawing. The screen reads the panel's own
 *  store (g_miniMode), so the values go there. */
void widgetsScreen(const char* json) {
  g_miniMode.widgets().clear();
  g_miniMode.widgets().put(json, std::strlen(json), millis());
}

/** A home server tells the panel `m` the charge of the UPS. */
void upsCharge(MiniMode& m, int percent) {
  char json[120];
  std::snprintf(json, sizeof(json),
                "{\"title\":\"UPS\",\"ttl\":600,\"layout\":\"battery\",\"items\":["
                "{\"name\":\"Charge\",\"v\":%d,\"u\":\"%%\"}]}", percent);
  m.widgets().put(json, std::strlen(json), millis());
}

/** Alerts of eight areas for the map: all of a region or only some of its
 *  districts, red and yellow, and a red district in a yellow region. */
void usualAlerts() {
  world.map.note(16, 2, false);    // Luhansk
  world.map.note(28, 2, false);    // Donetsk
  world.map.note(12, 2, false);    // Zaporizhzhia
  world.map.note(22, 2, false);    // Kharkiv
  world.map.note(20, 2, true);     // Sumy: some districts
  world.map.note(9, 1, false);     // Dnipro: yellow, some districts red
  world.map.note(9, 2, true);
  world.map.note(25, 1, false);    // Chernihiv
  world.map.note(23, 1, true);     // Kherson: some districts, yellow
}

/** The occupied territory on, with the alerts of the evening of 2026-12-30:
 *  Kherson region without an alert, its neighbours with one. */
void occupiedAlerts(Settings& s) {
  s.clock.miniMapOccupied = true;
  world.map.note(9999, 2, false);  // Crimea
  world.map.note(16, 2, false);    // Luhansk
  world.map.note(28, 2, true);     // Donetsk: some districts
  world.map.note(9, 2, true);      // Dnipro
  world.map.note(12, 1, true);     // Zaporizhzhia
  world.map.note(22, 1, true);     // Kharkiv
  world.map.note(20, 1, true);     // Sumy
  world.map.note(25, 1, true);     // Chernihiv
  world.map.note(19, 1, true);     // Poltava
}

/** Threat signs on, with drones, missiles and bombs in some regions. */
void usualThreats(Settings& s) {
  s.clock.miniMapKinds = true;
  world.kinds.note(25, Drone);
  world.kinds.note(20, Drone | Bomb);
  world.kinds.note(22, Ballistic | Bomb | Drone);
  world.kinds.note(28, Bomb);
  world.kinds.note(18, Missile);
  world.kinds.note(31, Mig);
  world.kinds.note(4, Other);
}

struct TargetAt { uint8_t kind; float lat, lon; };

/** Time goes by and the levels come again, but no target list does. */
void onlyLevelsCome(int seconds) {
  wait(seconds);
  world.mapAt = millis() - 5 * 1000;
}

/** The map screen with `region` enlarged; 0: the watched one. */
void oblast(Settings& s, uint16_t region, const char* lang) {
  show(s, kAlertMapPageMask, lang);
  usualAlerts();
  usualThreats(s);
  s.clock.miniMapViews = 2;
  s.clock.miniMapRegion = region;
}

/** Targets with a known place in the enlarged region, as the panel reads
 *  them from the list. */
void targetsAt(uint16_t region, std::initializer_list<TargetAt> targets) {
  const uint8_t area = mapArea(region);
  const AreaKinds others = world.kinds;
  world.kinds = AreaKinds(area);
  for (uint16_t id = 3; id <= 28; ++id)
    if (const uint8_t other = mapArea(id)) world.kinds.note(id, others.of(other));
  for (const TargetAt& target : targets) {
    uint8_t x, y;
    world.kinds.note(region, target.kind);
    if (oblastPoint(area, target.lat, target.lon, x, y)) world.kinds.marks.add(target.kind, x, y);
  }
}

/** The outage plan of group 1.1 on the power screen, in `layout`. */
void powerScreen(Settings& s, PowerLayout layout, const char* lang) {
  show(s, kPowerPageMask, lang);
  strlcpy(s.clock.miniPowerOperator, "yasno", sizeof(s.clock.miniPowerOperator));
  strlcpy(s.clock.miniPowerGroup, "1.1", sizeof(s.clock.miniPowerGroup));
  s.clock.miniPowerLayout = uint8_t(layout);
}

/** Emergency outages: the plan is off, but it stays on the screen. */
void emergencyOutages() {
  world.power.reportedPlan = false;
  world.power.emergency = true;
}

/** The plan comes from the backup source; its file changed `hours` ago. */
void backupPlan(int hours) {
  world.power.backup = true;
  world.power.changedAt = uint32_t(world.now) - uint32_t(hours) * 3600;
}

/** The operator has not published the plan of today yet. */
void planAwaited() {
  world.power.today.count = world.power.tomorrow.count = 0;
  world.power.reportedPlan = false;
  world.power.waiting = true;
}

/** The SvitloBot screen with a made-up channel key, reporting by `mode`. */
void svitlobotScreen(Settings& s, SvitlobotMode mode, const char* lang) {
  show(s, kSvitlobotPageMask, lang);
  s.clock.miniSvitlobotMode = uint8_t(mode);
  strlcpy(s.clock.miniSvitlobotKey, "test-key-123", sizeof(s.clock.miniSvitlobotKey));
  strlcpy(s.clock.miniSvitlobotHost, "192.168.1.60", sizeof(s.clock.miniSvitlobotHost));
}

/** The SvitloBot screen without power for the largest length the panel
 *  can count, with the longest service line (the oldest age). */
void longestOutage(Settings& s, const char* lang) {
  svitlobotScreen(s, SvitlobotMode::Host, lang);
  world.mains = Mains::Off;
  world.mainsMinutes = UINT32_MAX;
  world.svitlobotSentAt = kStartMillis - (kAgeDaysFromSec - 1) * 1000;   // "47 h"
}

/** A Shelly of `type` (uspmini::ShellyType) on the voltage screen. */
void voltageScreen(Settings& s, ShellyType type, const char* lang) {
  show(s, kVoltagePageMask, lang);
  strlcpy(s.clock.miniShellyHost, "192.168.1.50", sizeof(s.clock.miniShellyHost));
  s.clock.miniShellyType = uint8_t(type);
  s.clock.miniShellyPhase = 1;   // B (L2)
}

/** The second weather place: its name and where it is. */
void secondPlace(Settings& s, const char* name, float lat, float lon) {
  strlcpy(s.clock.weather2Name, name, sizeof(s.clock.weather2Name));
  s.clock.weather2Lat = lat;
  s.clock.weather2Lon = lon;
}

/** World clock number `i`: the city name and its time zone (POSIX rule). */
void worldCity(Settings& s, int i, const char* label, const char* posix) {
  strlcpy(s.clock.worldClocks[i].label, label, sizeof(s.clock.worldClocks[i].label));
  strlcpy(s.clock.worldClocks[i].posix, posix, sizeof(s.clock.worldClocks[i].posix));
}

/** An alert in Kyiv with the causes `threats` (uspmini::ThreatBits). */
void kyivAlert(uint8_t threats) {
  world.alert = Alert::Active;
  world.threats = threats;
}

/** A NEPTUN report of `state` for the Kharkiv region and its targets. */
void kharkivAlert(Settings& s, RegionalDisplay state, uint8_t threats) {
  s.clock.miniAlertRegion = 22;   // Kharkiv region
  world.regional = state;
  world.threats = threats;
}

/** The National Bank's official rates of USD, EUR and PLN. */
CurrencyRates nbuRates() {
  CurrencyRates r;
  r.rows[0] = {RateKind::Official, 419834, 0};   // 41.9834 hryvnias
  r.rows[1] = {RateKind::Official, 489037, 0};
  r.rows[2] = {RateKind::Official, 115508, 0};
  strlcpy(r.date, "16.12.2026", sizeof(r.date));
  return r;
}

// Time zones of the world clock cases.
const char* const kWarsaw = "CET-1CEST,M3.5.0,M10.5.0/3";
/** Warsaw as the second clock. */
void secondClock(Settings& s) {
  strlcpy(s.clock.clock2Label, "ВАРШАВА", sizeof(s.clock.clock2Label));
  strlcpy(s.clock.clock2Posix, kWarsaw, sizeof(s.clock.clock2Posix));
}
const char* const kLondon = "GMT0BST,M3.5.0/1,M10.5.0";
const char* const kNewYork = "EST5EDT,M3.2.0,M11.1.0";
const char* const kTokyo = "JST-9";

// ---- the cases ----------------------------------------------------------
/** One picture of a panel screen. */
struct Case {
  const char* name;
  void (*setup)(Settings& s);   // the settings and `world` of the case
  void (*later)() = nullptr;    // changes of `world` before the second drawing
  // What happens before the first drawing: a request of the web page, or
  // drawings at an earlier time.
  void (*before)(MiniMode& m, const Settings& s) = nullptr;
  int step = 61;                // seconds between the two drawings
};

// 1 January 2027, 00:00 in Kyiv.
constexpr time_t kNewYear = 1798754400;
// The alert of the case "clock-all-clear" began 1 hour 24 minutes earlier.
constexpr int kAlertLength = 84 * 60;

const Case kCases[] = {
    // ---- clock screen ----
    {"clock-uk", [](Settings& s) { show(s, kTimePageMask); }},
    // All dots are taken away: see also checkDotsOff().
    {"clock-no-dots", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniDotsOff = kAllDots;
     }},
    // Without the dots the bottom line and the frame still tell the alert.
    {"clock-no-dots-alert-frame", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniDotsOff = kAllDots;
       s.clock.miniAlertPriority = false;
       s.clock.miniAlertFrame = true;
       kyivAlert(Missile);
     }},
    // Only the alerts and the outage schedule: two dots side by side.
    {"clock-two-dots", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniDotsOff = 1 | 4 | 16;
     }},
    {"clock-ru-seconds-second-city", [](Settings& s) {
       show(s, kTimePageMask, "ru");
       s.clock.miniTimeFormat = 1;   // 14:25:00 in one size
       s.clock.miniDateFormat = 0;
       strlcpy(s.clock.clock2Label, "ВАРШАВА", sizeof(s.clock.clock2Label));
       strlcpy(s.clock.clock2Posix, kWarsaw, sizeof(s.clock.clock2Posix));
     }},
    {"clock-en-own-colours", [](Settings& s) {
       show(s, kTimePageMask, "en");
       s.clock.miniSecondsPosition = uint8_t(SecondsPosition::UpperRight);
       s.clock.miniBackground = 0x203A5C;   // dark blue
       s.clock.miniClockColors[int(ClockRole::Digits)] = 0xFFD54F;
       s.clock.miniClockColors[int(ClockRole::Colon)] = 0xFF7043;
       s.clock.miniClockColors[int(ClockRole::City)] = 0x80DEEA;
       world.updateVersion = "0.9.1";   // an arrow and the version after the address
     }},
    // The large clock on flip cards, in every layout.
    {"clock-flip", [](Settings& s) {
       show(s, kTimePageMask);
       flipClock(s, 0);
     }},
    {"clock-flip-compact-seconds", [](Settings& s) {
       show(s, kTimePageMask);
       flipClock(s, 2);
     }},
    {"clock-flip-seconds-second-city-ru", [](Settings& s) {
       show(s, kTimePageMask, "ru");
       flipClock(s, 1);
       secondClock(s);
     }},
    {"clock-flip-second-city-en", [](Settings& s) {
       show(s, kTimePageMask, "en");
       flipClock(s, 0);
       secondClock(s);
     }},
    {"clock-flip-second-city-own-colours", [](Settings& s) {
       show(s, kTimePageMask);
       flipClock(s, 2);
       secondClock(s);
       s.clock.miniBackground = 0x203A5C;   // dark blue
       s.clock.miniClockColors[int(ClockRole::Digits)] = 0xFFD54F;
       s.clock.miniClockColors[int(ClockRole::Seconds)] = 0xFF7043;
     }},
    {"clock-flip-no-time", [](Settings& s) {
       show(s, kTimePageMask);
       flipClock(s, 1);
       world.clockSet = false;
     }},
    {"clock-flip-alert-background", [](Settings& s) {
       show(s, kTimePageMask);
       flipClock(s, 0);
       s.clock.miniAlertPriority = false;
       kyivAlert(Missile);
     }},
    {"clock-no-wifi-no-time", [](Settings& s) {
       show(s, kTimePageMask);
       world.wifi = false;
       world.clockSet = false;
       world.weatherSeen = false;
       world.alert = Alert::Unknown;   // nothing about alerts came either
     }},
    {"clock-curfew", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniCurfewOn = true;   // 00:00 to 05:00
       world.now = 1797377400;        // 16.12.2026 01:30 in Kyiv
     }},
    {"clock-all-clear", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniAlertPriority = false;
       kyivAlert(Drone);
     }, [] { world.alert = Alert::Clear; },
     [](MiniMode& m, const Settings& s) {   // the panel saw the alert begin
       wait(-kAlertLength);
       m.service(s);
       wait(kAlertLength);
     }},
    {"clock-alerts-off", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniAlertsOn = false;
       kyivAlert(Ballistic);   // not shown: alerts are off
     }},
    {"clock-colour-gains", [](Settings& s) {
       show(s, kTimePageMask);
       s.display.rGain = 120;   // a panel that shows cold colours, made warmer
       s.display.gGain = 95;
       s.display.bGain = 70;
     }},
    // ---- colour themes (src/MiniTheme.h) ----
    {"theme-contrast-clock-uk", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniTheme = uint8_t(Theme::Contrast);
     }},
    {"theme-blue-yellow-weather-uk", [](Settings& s) {
       show(s, kWeatherPageMask);
       s.clock.miniForecastDays = 3;
       s.clock.miniTheme = uint8_t(Theme::BlueYellow);
     }},
    {"theme-forest-power-uk", [](Settings& s) {
       powerScreen(s, PowerLayout::Bands, "uk");
       s.clock.miniTheme = uint8_t(Theme::Forest);
     }},
    {"theme-warm-currency-uk", [](Settings& s) {
       show(s, kCurrencyPageMask);
       world.rates = nbuRates();
       s.clock.miniTheme = uint8_t(Theme::Warm);
     }},
    // An alert and its test look the same in every theme.
    {"theme-alert", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniTheme = uint8_t(Theme::Contrast);
       kyivAlert(Ballistic);
     }},
    {"theme-test-alert", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniTheme = uint8_t(Theme::Warm);
     }, nullptr, [](MiniMode& m, const Settings&) { m.showTestAlert(120); }},
    // ---- weather screens ----
    {"weather-uk-forecast", [](Settings& s) {
       show(s, kWeatherPageMask);
       s.clock.miniForecastDays = 3;
     }},
    {"weather-uk-five-days", [](Settings& s) {
       show(s, kWeatherPageMask);
       s.clock.miniForecastDays = 5;
     }},
    // One step of the moving pictures (src/MiniWeatherMotion.h).
    {"weather-moving-rain-uk", [](Settings& s) { movingWeather(s, 61); }},
    {"weather-moving-fog-uk", [](Settings& s) { movingWeather(s, 45); }},
    {"weather-moving-storm-uk", [](Settings& s) { movingWeather(s, 95); }},
    {"weather-moving-two-places", [](Settings& s) {
       movingWeather(s, 71);
       show(s, kWeatherPageMask | kWeather2PageMask);
       s.clock.miniWeatherLayout = 1;
       secondPlace(s, "Одеса", 46.48f, 30.73f);
       world.weather2.code = 0;
     }},
    {"weather-en-now-air", [](Settings& s) {
       show(s, kWeatherPageMask, "en");
       s.clock.miniAirOn = true;
       world.airKnown = true;
     }},
    {"weather-ru-stale", [](Settings& s) {
       show(s, kWeatherPageMask, "ru");
       world.weatherFresh = false;
     }},
    {"weather-en-old-air", [](Settings& s) {
       show(s, kWeatherPageMask, "en");
       s.clock.miniAirOn = true;
       world.airKnown = true;
       world.airOld = true;   // kept on the screen with a "?" mark
     }},
    {"weather-two-places-old", [](Settings& s) {
       show(s, kWeatherPageMask | kWeather2PageMask);
       s.clock.miniWeatherLayout = 1;
       secondPlace(s, "Львів", 49.84f, 24.03f);
       world.weatherFresh = false;    // both forecasts are old: still shown
       world.weather2Fresh = false;
     }},
    {"weather-place-and-summary-old-uk", [](Settings& s) {
       show(s, kWeatherPageMask | kWeather2PageMask);
       s.clock.miniWeatherLayout = 2;
       secondPlace(s, "Львів", 49.84f, 24.03f);
       world.weather2Fresh = false;   // only the second place is old
     }},
    {"weather2-ru-old", [](Settings& s) {
       show(s, kWeather2PageMask, "ru");
       secondPlace(s, "Одесса", 46.48f, 30.73f);
       world.weather2Fresh = false;
     }},
    {"weather-two-places", [](Settings& s) {
       show(s, kWeatherPageMask | kWeather2PageMask);
       s.clock.miniWeatherLayout = 1;
       secondPlace(s, "Львів", 49.84f, 24.03f);
     }},
    {"weather-place-and-summary-en", [](Settings& s) {
       show(s, kWeatherPageMask | kWeather2PageMask, "en");
       s.clock.miniWeatherLayout = 2;
       s.clock.miniForecastDays = 3;
       s.clock.miniAirOn = true;
       world.airKnown = true;
       secondPlace(s, "Warsaw", 52.23f, 21.01f);
     }},
    {"weather-place-and-summary-five-days-uk", [](Settings& s) {
       show(s, kWeatherPageMask | kWeather2PageMask);
       s.clock.miniWeatherLayout = 2;
       s.clock.miniForecastDays = 5;
       secondPlace(s, "Львів", 49.84f, 24.03f);
     }},
    {"weather2-ru-five-days", [](Settings& s) {
       show(s, kWeather2PageMask, "ru");
       s.clock.miniForecastDays = 5;
       secondPlace(s, "Одесса", 46.48f, 30.73f);
     }},
    {"weather2-ru", [](Settings& s) {
       show(s, kWeather2PageMask, "ru");
       s.clock.miniForecastDays = 2;
       secondPlace(s, "Одесса", 46.48f, 30.73f);
     }},
    // ---- power screens ----
    {"power-bands-uk", [](Settings& s) { powerScreen(s, PowerLayout::Bands, "uk"); }},
    {"power-list-ru", [](Settings& s) { powerScreen(s, PowerLayout::List, "ru"); }},
    {"power-grid-en", [](Settings& s) { powerScreen(s, PowerLayout::Grid, "en"); }},
    {"power-grid-large-cells", [](Settings& s) {
       powerScreen(s, PowerLayout::Grid, "uk");
       s.clock.miniPowerLargeCells = true;   // no progress bar and no note
       world.power.tomorrow = PowerDay{};    // no plan of tomorrow: the largest cells
     }},
    {"power-bands-old-uk", [](Settings& s) {
       powerScreen(s, PowerLayout::Bands, "uk");
       world.power.fresh = false;   // the last request failed: the plan stays
     }},
    {"power-list-old-ru", [](Settings& s) {
       powerScreen(s, PowerLayout::List, "ru");
       world.power.snapshotAt -= 3 * 3600;   // no answer for three hours
     }},
    {"power-old-other-day", [](Settings& s) {
       powerScreen(s, PowerLayout::Grid, "en");
       world.power.fresh = false;
       wait(86400);   // the kept plan is of other days now: it is not drawn
     }},
    {"power-backup-bands-uk", [](Settings& s) {
       powerScreen(s, PowerLayout::Bands, "uk");
       backupPlan(1);   // SvitloPulse does not answer
     }},
    {"power-backup-large-cells-ru", [](Settings& s) {
       powerScreen(s, PowerLayout::Grid, "ru");
       s.clock.miniPowerLargeCells = true;
       backupPlan(24);   // the backup file did not change since yesterday
       world.power.tomorrow = PowerDay{};
     }},
    {"power-backup-emergency-en", [](Settings& s) {
       powerScreen(s, PowerLayout::List, "en");
       backupPlan(3);
       emergencyOutages();
     }},
    {"power-bands-emergency-uk", [](Settings& s) {
       powerScreen(s, PowerLayout::Bands, "uk");
       emergencyOutages();
     }},
    {"power-grid-emergency-until-ru", [](Settings& s) {
       powerScreen(s, PowerLayout::Grid, "ru");
       emergencyOutages();
       world.power.restoreAt = int64_t(world.now) + 95 * 60;
     }},
    {"power-list-unsure-uk", [](Settings& s) {
       powerScreen(s, PowerLayout::List, "uk");
       world.power.reportedPlan = false;   // the source does not confirm the plan
     }},
    {"power-waiting-uk", [](Settings& s) {
       powerScreen(s, PowerLayout::Bands, "uk");
       planAwaited();
     }},
    {"power-list-waiting-ru", [](Settings& s) {
       powerScreen(s, PowerLayout::List, "ru");
       planAwaited();
     }},
    {"power-grid-waiting-en", [](Settings& s) {
       powerScreen(s, PowerLayout::Grid, "en");
       planAwaited();
     }},
    {"power-list-emergency-en", [](Settings& s) {
       powerScreen(s, PowerLayout::List, "en");
       emergencyOutages();
     }},
    {"power-compare-emergency-uk", [](Settings& s) {
       powerScreen(s, PowerLayout::Compare, "uk");
       emergencyOutages();
     }},
    {"power-compare-host-waiting-ru", [](Settings& s) {
       powerScreen(s, PowerLayout::CompareHost, "ru");
       planAwaited();
     }},
    // No network and no time server: the kept plan is marked old.
    {"power-grid-offline-uk", [](Settings& s) {
       powerScreen(s, PowerLayout::Grid, "uk");
       world.wifi = world.clockConfirmed = false;
     }},
    // A changed plan within the same hour: every changed cell is drawn again.
    {"power-grid-new-plan-uk", [](Settings& s) {
       powerScreen(s, PowerLayout::Grid, "uk");
     }, [] {
       for (uint8_t i = 0; i < world.power.today.count; ++i) {
         auto& kind = world.power.today.slots[i].kind;
         kind = kind == PowerSlot::Off ? PowerSlot::NotPlanned : PowerSlot::Off;
       }
       ++world.revision;   // as MiniClient does after an answer
     }},
    {"power-no-data", [](Settings& s) {
       powerScreen(s, PowerLayout::Bands, "uk");
       world.power = PowerSnapshot{};   // no plan came
     }},
    // ---- SvitloBot screen ----
    {"svitlobot-uk", [](Settings& s) { svitlobotScreen(s, SvitlobotMode::Panel, "uk"); }},
    {"svitlobot-off-ru", [](Settings& s) {
       svitlobotScreen(s, SvitlobotMode::Host, "ru");
       world.mains = Mains::Off;      // the panel saw the power go 47 minutes ago
       world.mainsSeen = true;
       world.mainsMinutes = 47;
       world.svitlobotSentAt = kStartMillis - 46 * 60 * 1000;   // "no power" went out then
     }},
    {"svitlobot-days-en", [](Settings& s) {
       svitlobotScreen(s, SvitlobotMode::Panel, "en");
       world.mainsMinutes = 26 * 60 + 22;   // over a day: the start has its date
     }},
    {"svitlobot-hours-only-uk", [](Settings& s) {
       svitlobotScreen(s, SvitlobotMode::Panel, "uk");
       world.mainsMinutes = 126 * 60 + 5;   // from 100 hours on: no minutes
     }},
    {"svitlobot-key-error-uk", [](Settings& s) {
       svitlobotScreen(s, SvitlobotMode::Panel, "uk");
       world.mainsSeen = true;
       world.svitlobotStatus = 403;   // the service does not know the key
     }},
    {"svitlobot-waiting-uk", [](Settings& s) {
       svitlobotScreen(s, SvitlobotMode::Host, "uk");
       world.mains = Mains::Unknown;  // the ping device was not checked yet
       world.sourceChecked = false;
     }},
    {"svitlobot-no-clock-en", [](Settings& s) {
       svitlobotScreen(s, SvitlobotMode::Panel, "en");
       world.clockSet = false;        // no time yet: no "since" line
       world.svitlobotStatus = 429;   // the service asks to slow down
     }},
    {"svitlobot-clock-comes-uk", [](Settings& s) {
       svitlobotScreen(s, SvitlobotMode::Panel, "uk");
       world.clockSet = false;        // "або більше" at first ...
     }, [] { world.clockSet = true; }},   // ... then the start with "або раніше"
    {"svitlobot-source-late-ru", [](Settings& s) {
       svitlobotScreen(s, SvitlobotMode::Shelly, "ru");
       world.sourceCheckedAt = kStartMillis - 130 * 1000;   // late checks: said before ...
       world.svitlobotStatus = 403;   // ... the report that was not taken
     }},
    // The largest length the panel can count, in every language: the
    // digits and the words must stay inside the card.
    {"svitlobot-longest-uk", [](Settings& s) { longestOutage(s, "uk"); }},
    {"svitlobot-longest-ru", [](Settings& s) { longestOutage(s, "ru"); }},
    {"svitlobot-longest-en", [](Settings& s) { longestOutage(s, "en"); }},
    {"svitlobot-disabled-ru", [](Settings& s) {
       show(s, kSvitlobotPageMask, "ru");   // no key: SvitloBot is off
     }},
    // ---- voltage screens ----
    {"voltage-3-phases-uk", [](Settings& s) { voltageScreen(s, ShellyType::ThreePhase, "uk"); }},
    {"voltage-low-en", [](Settings& s) {
       voltageScreen(s, ShellyType::Em1, "en");
       world.shelly.count = 1;
       world.shelly.volts[0] = 196.4f;
     }},
    {"voltage-no-answer-ru", [](Settings& s) {
       voltageScreen(s, ShellyType::ThreePhase, "ru");
       world.shellyFails = 3;
     }},
    // ---- rates and fuel ----
    {"currency-privat-uk", [](Settings& s) { show(s, kCurrencyPageMask); }},
    {"currency-nbu-en", [](Settings& s) {
       show(s, kCurrencyPageMask, "en");
       s.clock.miniCurrencySource = uint8_t(CurrencySource::Nbu);
       s.clock.miniCurrencyList = kCurrencyAll;
       world.rates = nbuRates();
     }},
    {"currency-old-ru", [](Settings& s) {
       show(s, kCurrencyPageMask, "ru");
       world.ratesAge = RatesAge::Stale;
       world.ratesAt = kStartMillis - 5 * 3600 * 1000UL;
     }},
    {"currency-days-old-uk", [](Settings& s) {
       show(s, kCurrencyPageMask);
       world.ratesAge = RatesAge::Stale;   // three days without an answer
       world.ratesAt = kStartMillis;
       wait(3 * 86400);
     }},
    {"crypto-uk", [](Settings& s) { show(s, kCryptoPageMask); }},
    {"crypto-small-prices-en", [](Settings& s) {
       show(s, kCryptoPageMask, "en");
       s.clock.miniCoinList = (1UL << 3) | (1UL << 5) | (1UL << 22);   // XRP, DOGE, PEPE
       world.crypto.units[0] = 234;          // 2.34 dollars
       world.crypto.units[1] = 38123400;     // 0.381234 dollars
       world.crypto.decimals[1] = 8;
       world.crypto.units[2] = 1789;         // 0.00001789 dollars
       world.crypto.decimals[2] = 8;
     }},
    {"fuel-uk", [](Settings& s) { show(s, kFuelPageMask); }},
    {"fuel-other-chains-en", [](Settings& s) {
       show(s, kFuelPageMask, "en");
       s.clock.miniFuelList = 1 | 2 | 16 | 32;   // WOG, OKKO, Marshal, Autotrans
     }},
    // The average row has a short grey name that must fit whole.
    {"fuel-average-uk", [](Settings& s) {
       show(s, kFuelPageMask);
       s.clock.miniFuelList = 1 | 2 | 4 | 64;   // WOG, OKKO, KLO and the average
     }},
    {"fuel-average-ru", [](Settings& s) {
       show(s, kFuelPageMask, "ru");
       s.clock.miniFuelList = 1 | 64;   // WOG and the average
     }},
    {"fuel-average-en", [](Settings& s) {
       show(s, kFuelPageMask, "en");
       s.clock.miniFuelList = 32 | 64;   // Autotrans and the average
     }},
    // ---- Formula 1 (src/MiniSports.h) ----
    {"sports-uk", [](Settings& s) { show(s, kSportsPageMask); }},
    {"sports-sprint-started-en", [](Settings& s) {
       show(s, kSportsPageMask, "en");
       // The second weekend: two sessions are over, the calendar is new.
       wait(9 * 86400 + 10 * 3600);
       world.sports.at = uint32_t(world.now - 3600);
     }},
    {"sports-sprint-uk", [](Settings& s) {
       show(s, kSportsPageMask);
       wait(9 * 86400);   // the sprint weekend, before its first session
       world.sports.at = uint32_t(world.now - 3600);
     }},
    {"sports-race-uk", [](Settings& s) { showSports(s, SportsView::Race); }},
    {"sports-drivers-ru", [](Settings& s) { showSports(s, SportsView::Drivers, "ru"); }},
    {"sports-teams-en", [](Settings& s) { showSports(s, SportsView::Teams, "en"); }},
    {"sports-matches-uk", [](Settings& s) { showSports(s, SportsView::Matches); }},
    {"sports-league-ru", [](Settings& s) { showSports(s, SportsView::League, "ru"); }},
    {"sports-matches-none-en", [](Settings& s) {
       showSports(s, SportsView::Matches, "en");
       s.clock.miniFootball = uint8_t(Football::UkraineInEurope);
       world.football.count = 0;   // no Ukrainian club plays in Europe now
     }},
    {"sports-tables-none-uk", [](Settings& s) {
       showSports(s, SportsView::Drivers);
       world.sportsKnown = false;   // no file has come yet
     }},
    {"sports-season-over-ru", [](Settings& s) {
       show(s, kSportsPageMask, "ru");
       world.sports.count = 0;   // no race planned yet
     }},
    // ---- events and reminders (src/MiniEvents.h) ----
    {"events-uk", [](Settings& s) { showEvents(s, kEvents); }},
    {"events-more-en", [](Settings& s) {
       showEvents(s, kEvents, "en");
       // Four places: the later events of both lists stay out.
       g_miniMode.setHomeEvents("2027-01-01 --:-- y - New Year\n2026-01-01 23:55 d - Lights off");
     }},
    {"events-none-ru", [](Settings& s) { showEvents(s, "", "ru"); }},
    // A reminder comes as a message over any screen, with the date.
    {"events-reminder-uk", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniEvents = "2026-12-16 14:56 n 30 Стоматолог, кабінет 12";
     }},
    // A short text does not stand beside the date, two words stay together.
    {"events-reminder-short-ru", [](Settings& s) {
       show(s, kTimePageMask, "ru");
       s.clock.miniEvents = "2026-12-16 14:56 n 30 После работы";
     }},
    // The longest text of an event, 24 letters: it has three lines.
    {"events-reminder-long-uk", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniEvents = "2026-12-16 14:56 n 30 ЩОМІСЯЧНИЙ ШИНОМОНТАЖ ШШ";
     }},
    // The first practice of the race calendar brings none, a sprint does.
    {"events-race-reminder-en", [](Settings& s) {
       showSports(s, SportsView::Calendar, "en");
       s.clock.miniSportsRemind = 30;
       wait(10 * 86400 + 4 * 3600 + 29 * 60);
       world.sports.at = uint32_t(world.now - 3600);
     }},
    // The longest name of a weekend and of a session: no letter is cut.
    {"events-race-reminder-long-uk", [](Settings& s) {
       showSports(s, SportsView::Calendar);
       s.clock.miniSportsRemind = 30;
       wait(9 * 86400 + 8 * 3600 + 29 * 60);
       world.sports.at = uint32_t(world.now - 3600);
       strlcpy(world.sports.weekend[1].name, "Emilia Romagna Grand GPs",
               sizeof(world.sports.weekend[1].name));
     }},
    // During an alert it waits (SAME_AS in tests/test_screens.py).
    {"events-reminder-alert", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniEvents = "2026-12-16 14:56 n 30 Стоматолог";
       kyivAlert(Ballistic);
     }},
    // ---- medicines (src/MiniMeds.h) ----
    {"meds-uk", [](Settings& s) { showMeds(s, kMeds); }},
    {"meds-private-en", [](Settings& s) {
       showMeds(s, kMeds, "en");
       s.clock.miniMedsPrivate = true;
       // The reminder would cover the list: this dose is put off.
       g_miniMode.answerDose(s.clock, kMedsDay + 14 * 60 + 20, "Вітамін D", DoseState::Later);
     }},
    {"meds-none-ru", [](Settings& s) { showMeds(s, "", "ru"); }},
    {"meds-reminder-uk", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniMeds = kMedsDue;
     }},
    {"meds-reminder-more-ru", [](Settings& s) {
       show(s, kTimePageMask, "ru");
       s.clock.miniMeds =
           "1111111 2026-12-01 00:00 ---------- 14:26 Аспирин|100 мг\n"
           "1111111 2026-12-01 00:00 ---------- 14:26 Магний B6|2 таблетки\n"
           "1111111 2026-12-01 00:00 ---------- 14:26 Цинк|1 таблетка\n"
           "1111111 2026-12-01 00:00 ---------- 14:26 Витамин C|500 мг\n"
           "1111111 2026-12-01 00:00 ---------- 14:26 Железо|1 капсула\n";
     }},
    {"meds-reminder-private-en", [](Settings& s) {
       show(s, kTimePageMask, "en");
       s.clock.miniMeds = kMedsDue;
       s.clock.miniMedsPrivate = true;
     }},
    // During an alert it waits (SAME_AS in tests/test_screens.py).
    {"meds-reminder-alert", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniMeds = kMedsDue;
       kyivAlert(Ballistic);
     }},
    // ---- alert map (src/MiniAlertMap.h) ----
    {"map-uk", [](Settings& s) {
       show(s, kAlertMapPageMask);
       usualAlerts();
     }},
    {"map-region-en", [](Settings& s) {
       show(s, kAlertMapPageMask, "en");
       s.clock.miniAlertRegion = 20;   // Sumy: the white line is around it
       usualAlerts();
     }},
    // New levels redraw only the map; the old ones leave no trace.
    {"map-all-red-ru", [](Settings& s) {
       show(s, kAlertMapPageMask, "ru");
       usualAlerts();
     }, []() {
       for (uint16_t region = 3; region <= 28; ++region) world.map.note(region, 2, false);
       world.map.note(31, 2, false);
       world.map.note(9999, 2, false);
       world.mapAt = millis();
       ++world.revision;
     }},
    {"map-old-uk", [](Settings& s) {
       show(s, kAlertMapPageMask);
       usualAlerts();
       world.mapAt -= 22 * 60 * 1000;   // the grey map hides all levels
     }},
    {"map-no-data-en", [](Settings& s) {
       show(s, kAlertMapPageMask, "en");
       world.mapKnown = false;
       world.clockSet = false;
     }},
    {"map-own-alert-uk", [](Settings& s) {
       show(s, kAlertMapPageMask);
       usualAlerts();
       world.map.note(31, 2, false);
       s.clock.miniAlertPriority = false;
       kyivAlert(Drone);
     }},
    {"map-alert-frame-uk", [](Settings& s) {
       show(s, kAlertMapPageMask);
       usualAlerts();
       world.map.note(31, 2, false);
       s.clock.miniAlertPriority = false;
       s.clock.miniAlertFrame = true;
       kyivAlert(Missile);
     }},
    // ---- the two views of the alert map (src/MiniMapViews.h) ----
    {"map-signs-uk", [](Settings& s) {
       show(s, kAlertMapPageMask);
       usualAlerts();
       usualThreats(s);
     }},
    // ---- occupied territory (src/MiniOccupied.h) ----
    // Dots on every kind of ground: no alert (Kherson region), whole regions
    // in red or yellow, and stripes. Then with the signs of the threats.
    {"map-occupied-uk", [](Settings& s) {
       show(s, kAlertMapPageMask);
       occupiedAlerts(s);
     }},
    {"map-occupied-signs-ru", [](Settings& s) {
       show(s, kAlertMapPageMask, "ru");
       occupiedAlerts(s);
       usualThreats(s);
     }},
    // Old levels: grey, but the occupied territory is still known.
    {"map-occupied-old-en", [](Settings& s) {
       show(s, kAlertMapPageMask, "en");
       occupiedAlerts(s);
       world.mapAt -= 22 * 60 * 1000;
     }},
    // The enlarged region: a part of it, all of it, and none of it.
    {"oblast-occupied-uk", [](Settings& s) {
       oblast(s, 23, "uk");
       s.clock.miniMapOccupied = true;
     }},
    {"oblast-occupied-all-ru", [](Settings& s) {
       oblast(s, 9999, "ru");
       world.map.note(9999, 2, false);
       s.clock.miniMapOccupied = true;
     }},
    {"oblast-occupied-none-uk", [](Settings& s) {
       oblast(s, 20, "uk");
       s.clock.miniMapOccupied = true;
     }},
    // All kinds of threats leave no room for the legend.
    {"oblast-occupied-kinds-ru", [](Settings& s) {
       oblast(s, 22, "ru");
       world.kinds.note(22, 63);
       s.clock.miniMapOccupied = true;
     }},
    // Every region with every kind: the signs never cover each other.
    {"map-signs-all-en", [](Settings& s) {
       show(s, kAlertMapPageMask, "en");
       usualThreats(s);
       for (uint16_t region = 3; region <= 28; ++region) world.kinds.note(region, 63);
       world.kinds.note(31, 63);
       world.kinds.note(9999, 63);
     }},
    // The levels are new, the targets some minutes older: two times.
    {"map-signs-older-ru", [](Settings& s) {
       show(s, kAlertMapPageMask, "ru");
       usualAlerts();
       usualThreats(s);
     }, []() { onlyLevelsCome(120); }},
    // The target list got older than five minutes: the signs go away, the
    // levels stay, and the bottom line says that the targets are unknown.
    {"map-signs-gone-uk", [](Settings& s) {
       show(s, kAlertMapPageMask);
       usualAlerts();
       usualThreats(s);
     }, []() { onlyLevelsCome(240); }},
    // Not the same: a new list without targets has a time.
    {"map-signs-none-uk", [](Settings& s) {
       show(s, kAlertMapPageMask);
       usualAlerts();
       s.clock.miniMapKinds = true;
     }, []() {
       onlyLevelsCome(240);
       world.kindsAt = millis();
     }},
    // The levels are too old and the targets are not, and the other way.
    {"map-signs-old-levels-en", [](Settings& s) {
       show(s, kAlertMapPageMask, "en");
       usualAlerts();
       usualThreats(s);
       world.mapAt -= 22 * 60 * 1000;
     }},
    {"map-signs-no-levels-ru", [](Settings& s) {
       show(s, kAlertMapPageMask, "ru");
       usualThreats(s);
       world.mapKnown = false;
     }},
    {"oblast-targets-gone-ru", [](Settings& s) { oblast(s, 22, "ru"); },
     []() { onlyLevelsCome(240); }},
    {"oblast-districts-uk", [](Settings& s) { oblast(s, 20, "uk"); }},
    {"oblast-all-kinds-ru", [](Settings& s) {
       oblast(s, 22, "ru");
       world.kinds.note(22, 63);
     }},
    {"oblast-all-kinds-en", [](Settings& s) {
       oblast(s, 13, "en");
       world.map.note(13, 1, false);
       world.kinds.note(13, 63);
     }},
    // Targets at their places: near Chernihiv, Snovsk, Nizhyn and Pryluky, two
    // of them so close that they share a sign.
    {"oblast-targets-uk", [](Settings& s) {
       oblast(s, 25, "uk");
       targetsAt(25, {{Drone, 51.49f, 31.29f}, {Drone, 51.50f, 31.30f}, {Drone, 51.82f, 31.95f},
                      {Missile, 51.05f, 31.89f}, {Ballistic, 50.59f, 32.39f}});
     }},
    // More targets than signs, also at the very border of the region.
    {"oblast-targets-many-ru", [](Settings& s) {
       oblast(s, 22, "ru");
       targetsAt(22, {{Drone, 50.27f, 35.5f}, {Drone, 50.2f, 36.5f}, {Drone, 50.0f, 36.23f},
                      {Drone, 49.7f, 37.6f}, {Drone, 49.4f, 38.0f}, {Drone, 49.2f, 37.3f},
                      {Drone, 48.9f, 36.3f}, {Drone, 49.4f, 35.4f}, {Drone, 49.7f, 36.3f},
                      {Drone, 49.9f, 35.1f}, {Drone, 49.4f, 36.8f}, {Bomb, 50.28f, 36.9f},
                      {Bomb, 49.98f, 37.9f}, {Ballistic, 50.0f, 36.3f}, {Mig, 48.7f, 37.0f}});
     }},
    {"oblast-no-record-en", [](Settings& s) { oblast(s, 27, "en"); }},
    {"oblast-no-record-uk", [](Settings& s) { oblast(s, 27, "uk"); }},
    // The city of Kyiv, and the Kyiv region around it with a hole.
    {"oblast-kyiv-city-uk", [](Settings& s) {
       oblast(s, 0, "uk");   // 0: the watched region, here the city
       world.map.note(31, 2, false);
       world.kinds.note(31, Ballistic);
       world.kinds.note(14, Drone);
     }},
    {"oblast-kyiv-region-ru", [](Settings& s) {
       oblast(s, 14, "ru");
       world.map.note(31, 2, false);
       world.map.note(14, 1, true);
       world.kinds.note(31, Ballistic);
       world.kinds.note(14, Drone);
     }},
    {"oblast-crimea-ru", [](Settings& s) {
       oblast(s, 9999, "ru");
       world.map.note(9999, 2, false);
     }},
    // Old levels and no target list: grey, and nothing is claimed.
    {"oblast-old-uk", [](Settings& s) {
       oblast(s, 22, "uk");
       world.mapAt -= 22 * 60 * 1000;
       world.kindsKnown = false;
     }},
    // Both views: the second one comes after the seconds per screen.
    {"map-both-views-uk", [](Settings& s) {
       oblast(s, 22, "uk");
       s.clock.miniMapViews = 3;
     }, []() { wait(15); }},
    // ---- world clock ----
    {"world-4-uk", [](Settings& s) {
       show(s, kWorldPageMask);
       worldCity(s, 0, "ВАРШАВА", kWarsaw);
       worldCity(s, 1, "ЛОНДОН", kLondon);
       worldCity(s, 2, "НЬЮ-ЙОРК", kNewYork);
       worldCity(s, 3, "ТОКІО", kTokyo);
     }},
    {"world-3-en", [](Settings& s) {
       show(s, kWorldPageMask, "en");
       worldCity(s, 0, "WARSAW", kWarsaw);
       worldCity(s, 1, "KATHMANDU", "<+0545>-5:45");
       worldCity(s, 2, "LOS ANGELES", "PST8PDT,M3.2.0,M11.1.0");
     }},
    {"world-2-ru-alert-frame", [](Settings& s) {
       show(s, kWorldPageMask, "ru");
       worldCity(s, 1, "ЛОС-АНДЖЕЛЕС", "PST8PDT,M3.2.0,M11.1.0");
       worldCity(s, 3, "АДЕЛАИДА", "ACST-9:30ACDT,M10.1.0,M4.1.0/3");
       s.clock.miniAlertPriority = false;
       s.clock.miniAlertFrame = true;
       kyivAlert(Drone);
     }},
    // A shorter reading and a missing sensor must erase the previous digits.
    {"aida64-live", [](Settings& s) {
       show(s, kTimePageMask, "en");
       pc = {{10000, 7100, 8050, 3100, 4900, 123456700, 9900}, 127};
     }, []() {
       pc = {{800, 4800, 1080, 1500, 4900, 1610, 420}, 127};
     }, [](MiniMode& m, const Settings&) { m.showPage(Page::Aida64); }, 1},
    // The priority PC screen (Aida64Settings::priority): with fresh
    // readings the PC screen is drawn without any request, and a screen
    // asked from the web page does not replace it. Both pictures must be
    // exactly those of "aida64-live" (SAME_AS in tests/test_screens.py).
    {"aida64-priority", [](Settings& s) {
       show(s, kTimePageMask, "en");
       s.aida64.priority = true;
       pc = {{10000, 7100, 8050, 3100, 4900, 123456700, 9900}, 127};
     }, []() {
       pc = {{800, 4800, 1080, 1500, 4900, 1610, 420}, 127};
     }, nullptr, 1},
    {"aida64-priority-asked", [](Settings& s) {
       show(s, kTimePageMask, "en");
       s.aida64.priority = true;
       pc = {{10000, 7100, 8050, 3100, 4900, 123456700, 9900}, 127};
     }, []() {
       pc = {{800, 4800, 1080, 1500, 4900, 1610, 420}, 127};
     }, [](MiniMode& m, const Settings&) { m.showPage(Page::Time); }, 1},
    // Without fresh readings the box changes nothing: the clock, exactly
    // as in "clock-uk".
    {"aida64-priority-stale", [](Settings& s) {
       show(s, kTimePageMask);
       s.aida64.priority = true;
     }},
    // An alert with the priority alert screen, and the test alert, take
    // the screen from the priority PC screen: exactly the alert pictures.
    {"aida64-priority-alert", [](Settings& s) {
       show(s, kTimePageMask);
       s.aida64.priority = true;
       pc = {{800, 4800, 1080, 1500, 4900, 1610, 420}, 127};
       kyivAlert(Ballistic);
     }},
    {"aida64-priority-test-alert", [](Settings& s) {
       show(s, kTimePageMask);
       s.aida64.priority = true;
       pc = {{800, 4800, 1080, 1500, 4900, 1610, 420}, 127};
     }, nullptr, [](MiniMode& m, const Settings&) { m.showTestAlert(120); }},
    {"aida64-partial", [](Settings& s) {
       show(s, kTimePageMask);
       pc = {{10000, 7100, 8050, 3100, 4900, 123456700, 9900}, 127};
     }, []() {
       pc = {{0, 0, 0, 3100, 0, 0, 0}, 105};
     }, [](MiniMode& m, const Settings&) { m.showPage(Page::Aida64); }, 1},
    // Yellow from the warning limits, red from the high ones.
    {"aida64-hot-uk", [](Settings& s) {
       show(s, kTimePageMask);
       pc = {{9300, 8800, 14250, 7400, 7100, 123456700, 250000}, 127};
     }, nullptr, [](MiniMode& m, const Settings&) { m.showPage(Page::Aida64); }, 1},
    {"aida64-fps", [](Settings& s) {
       show(s, kTimePageMask, "en");
       pc = {{1800, 7500, 8050, 2100, 4900, 0, 0, 6000}, 255};
     }, nullptr, [](MiniMode& m, const Settings&) { m.showPage(Page::Aida64); }, 1},
    {"aida64-fps-stop", [](Settings& s) {
       show(s, kTimePageMask, "en");
       pc = {{1800, 7500, 8050, 2100, 4900, 0, 0, 6000}, 255};
     }, []() { pc.values[7] = 0; },
     [](MiniMode& m, const Settings&) { m.showPage(Page::Aida64); }, 1},
    // Limits changed by the owner: 48 °C is red, a load of 8 % yellow.
    {"aida64-own-limits", [](Settings& s) {
       show(s, kTimePageMask, "en");
       s.aida64.limits.warn[kAidaLimitCpu] = 40;
       s.aida64.limits.high[kAidaLimitCpu] = 45;
       s.aida64.limits.warn[kAidaLimitLoad] = 5;
       pc = {{800, 4800, 1080, 1500, 4900, 1610, 420}, 127};
     }, nullptr, [](MiniMode& m, const Settings&) { m.showPage(Page::Aida64); }, 1},
    // A GPU temperature without a GPU load (graphics built into the CPU):
    // the screen stays as without a GPU.
    {"aida64-gpu-temp-only", [](Settings& s) {
       show(s, kTimePageMask, "en");
       pc = {{10000, 7100, 8050, 3100, 4900, 123456700, 9900, 0, 0, 4600}, 127 | 512};
     }, []() {
       pc = {{800, 4800, 1080, 1500, 4900, 1610, 420, 0, 0, 4600}, 127 | 512};
     }, [](MiniMode& m, const Settings&) { m.showPage(Page::Aida64); }, 1},
    // With GPU readings the GPU takes the second card and the memory
    // load moves to the first line; the game layout shows GPU and CPU.
    {"aida64-gpu", [](Settings& s) {
       show(s, kTimePageMask, "en");
       pc = {{2300, 6100, 6540, 4100, 4400, 161000, 4200, 0, 6400, 7700}, 0x37f};
     }, nullptr, [](MiniMode& m, const Settings&) { m.showPage(Page::Aida64); }, 1},
    // The owner's large temperature changes places with the load. A shorter
    // reading must erase the previous digits.
    {"aida64-large-temperature", [](Settings& s) {
       show(s, kTimePageMask, "en");
       s.aida64.largeTemperature = true;
       pc = {{10000, 10400, 6540, 4100, 4400, 161000, 4200, 0, 10000, 9900}, 0x37f};
     }, []() {
       pc = {{2300, 6100, 6540, 4100, 4400, 161000, 4200, 0, 6400, 7700}, 0x37f};
     }, [](MiniMode& m, const Settings&) { m.showPage(Page::Aida64); }, 1},
    // Three digits fit the card; the memory has no temperature and keeps
    // its load large.
    {"aida64-large-temperature-hot-ram", [](Settings& s) {
       show(s, kTimePageMask);
       s.aida64.largeTemperature = true;
       pc = {{10000, 10400, 14250, 7400, 7100, 123456700, 250000}, 127};
     }, nullptr, [](MiniMode& m, const Settings&) { m.showPage(Page::Aida64); }, 1},
    // A CPU without a temperature sensor keeps its load large too.
    {"aida64-large-temperature-no-sensor", [](Settings& s) {
       show(s, kTimePageMask, "en");
       s.aida64.largeTemperature = true;
       pc = {{2300, 0, 6540, 4100, 4400, 161000, 4200}, 125};
     }, nullptr, [](MiniMode& m, const Settings&) { m.showPage(Page::Aida64); }, 1},
    {"aida64-gpu-fps-uk", [](Settings& s) {
       show(s, kTimePageMask);
       pc = {{4200, 7100, 9050, 5200, 4900, 0, 0, 14400, 9900, 8900}, 0x3ff};
     }, nullptr, [](MiniMode& m, const Settings&) { m.showPage(Page::Aida64); }, 1},
    // ---- home server values (src/MiniWidget.h, issue 108) ----
    {"widgets-rows-colours-uk", [](Settings& s) { show(s, kWidgetsPageMask); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"Дім\",\"ttl\":600,\"items\":["
                     "{\"name\":\"Температура\",\"v\":21.456,\"d\":1,\"u\":\"°C\"},"
                     "{\"name\":\"CO2\",\"v\":1250,\"u\":\"ppm\",\"hi\":1000},"
                     "{\"name\":\"Протікання\",\"v\":\"так\",\"st\":\"bad\"},"
                     "{\"name\":\"Бекап\",\"v\":\"OK\",\"st\":\"ok\"}]}");
     }},
    {"widgets-single-en", [](Settings& s) { show(s, kWidgetsPageMask, "en"); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"Fridge\",\"ttl\":600,\"layout\":\"single\",\"items\":["
                     "{\"name\":\"Temperature\",\"v\":4.31,\"d\":1,\"u\":\"°C\",\"lo\":1,\"hi\":6}]}");
     }},
    {"widgets-status-ru", [](Settings& s) { show(s, kWidgetsPageMask, "ru"); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"ИБП\",\"ttl\":600,\"layout\":\"status\",\"status\":\"От батареи\","
                     "\"items\":[{\"name\":\"Заряд\",\"v\":38,\"u\":\"%\",\"lo\":50}]}");
     }},
    {"widgets-status-text-uk", [](Settings& s) { show(s, kWidgetsPageMask); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"Сервер\",\"ttl\":600,\"layout\":\"status\",\"status\":\"Усе гаразд\","
                     "\"items\":[{\"name\":\"Proxmox\",\"v\":\"працює\",\"st\":\"ok\"}]}");
     }},
    // Wide values are never cut (review of PR 149): all eight digits stay,
    // in smaller letters, and the unit goes on its own line.
    {"widgets-single-wide-en", [](Settings& s) { show(s, kWidgetsPageMask, "en"); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"Network\",\"ttl\":600,\"layout\":\"single\",\"items\":["
                     "{\"name\":\"RX\",\"v\":12345678,\"u\":\"bytes/sec\"}]}");
     }},
    // The widest value there is: 16 of the widest letter, with "!" and a unit.
    {"widgets-status-widest-uk", [](Settings& s) { show(s, kWidgetsPageMask); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"Тест\",\"ttl\":600,\"layout\":\"status\",\"status\":\"Перевірка\","
                     "\"items\":[{\"name\":\"N\",\"v\":\"WWWWWWWWWWWWWWWW\",\"u\":\"units\","
                     "\"st\":\"warn\"}]}");
     }},
    // A UPS or a power station: layout "battery".
    {"widgets-battery-uk", [](Settings& s) { show(s, kWidgetsPageMask); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"EcoFlow\",\"ttl\":600,\"layout\":\"battery\",\"status\":\"Від мережі\","
                     "\"items\":[{\"name\":\"Заряд\",\"v\":92,\"u\":\"%\",\"lo\":30},"
                     "{\"name\":\"Вхід\",\"v\":410,\"u\":\"Вт\"},"
                     "{\"name\":\"Вихід\",\"v\":145,\"u\":\"Вт\"},"
                     "{\"name\":\"Залишилось\",\"v\":\"6:20\",\"u\":\"год\"}]}");
     }},
    // A low charge (yellow), a load that is too high and a time not known.
    {"widgets-battery-low-ru", [](Settings& s) { show(s, kWidgetsPageMask, "ru"); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"ИБП\",\"ttl\":600,\"layout\":\"battery\",\"status\":\"От батареи\","
                     "\"items\":[{\"name\":\"Заряд\",\"v\":18,\"u\":\"%\",\"lo\":30},"
                     "{\"name\":\"Нагрузка\",\"v\":85,\"u\":\"%\",\"hi\":80},"
                     "{\"name\":\"Осталось\",\"v\":null,\"u\":\"мин\"}]}");
     }},
    // The widest charge, with "!" before it, and nothing else.
    {"widgets-battery-widest-en", [](Settings& s) { show(s, kWidgetsPageMask, "en"); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"UPS\",\"ttl\":600,\"layout\":\"battery\","
                     "\"items\":[{\"name\":\"Charge\",\"v\":99.99,\"u\":\"%\",\"st\":\"bad\"}]}");
     }},
    // The charge is not known: an empty battery and a dash.
    {"widgets-battery-unknown-uk", [](Settings& s) { show(s, kWidgetsPageMask); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"ДБЖ\",\"ttl\":600,\"layout\":\"battery\",\"status\":\"Немає зв'язку\","
                     "\"items\":[{\"name\":\"Заряд\",\"v\":null,\"u\":\"%\"},"
                     "{\"name\":\"Навантаження\",\"v\":null,\"u\":\"%\"}]}");
     }},
    // A minute after "ttl" ran out: all grey, the age in place of the status.
    {"widgets-battery-old-uk", [](Settings& s) { show(s, kWidgetsPageMask); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"ДБЖ\",\"ttl\":30,\"keep\":600,\"layout\":\"battery\","
                     "\"status\":\"Від мережі\",\"items\":["
                     "{\"name\":\"Заряд\",\"v\":64,\"u\":\"%\"},"
                     "{\"name\":\"Навантаження\",\"v\":28,\"u\":\"%\"}]}");
     }},
    // Layout "cards": a server, all four values in order.
    {"widgets-cards-ru", [](Settings& s) { show(s, kWidgetsPageMask, "ru"); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"Proxmox\",\"ttl\":180,\"layout\":\"cards\",\"items\":["
                     "{\"name\":\"CPU\",\"v\":42.3,\"u\":\"%\",\"d\":0,\"hi\":90},"
                     "{\"name\":\"Память\",\"v\":64,\"u\":\"%\",\"hi\":90},"
                     "{\"name\":\"Темп. CPU\",\"v\":53,\"u\":\"°C\",\"hi\":80},"
                     "{\"name\":\"NVMe\",\"v\":61,\"u\":\"°C\",\"hi\":75}]}");
     }},
    // A solar inverter; the grid is off (docs/LOCAL_API.md).
    {"widgets-cards-inverter-uk", [](Settings& s) { show(s, kWidgetsPageMask); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"Інвертор\",\"ttl\":180,\"layout\":\"cards\",\"items\":["
                     "{\"name\":\"Батарея\",\"v\":78,\"u\":\"%\",\"lo\":30},"
                     "{\"name\":\"Сонце\",\"v\":2430,\"d\":0,\"u\":\"Вт\"},"
                     "{\"name\":\"Дім\",\"v\":920,\"d\":0,\"u\":\"Вт\"},"
                     "{\"name\":\"Мережа\",\"v\":\"немає\",\"st\":\"bad\"}]}");
     }},
    // Yellow, red, not known and a long value; the frame of an alert.
    {"widgets-cards-colours-uk", [](Settings& s) {
       show(s, kWidgetsPageMask);
       s.clock.miniAlertPriority = false;
       s.clock.miniAlertFrame = true;
       kyivAlert(Drone);
     },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"Сервер\",\"ttl\":180,\"layout\":\"cards\",\"items\":["
                     "{\"name\":\"Процесор\",\"v\":100,\"u\":\"%\",\"st\":\"bad\"},"
                     "{\"name\":\"Диск\",\"v\":null,\"u\":\"%\"},"
                     "{\"name\":\"Температура\",\"v\":88.5,\"u\":\"°C\",\"hi\":80},"
                     "{\"name\":\"Мережа\",\"v\":123456.78,\"u\":\"Мбіт/с\"}]}");
     }},
    // Three values: the last card is as wide as the screen.
    {"widgets-cards-three-en", [](Settings& s) { show(s, kWidgetsPageMask, "en"); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"Home\",\"ttl\":180,\"layout\":\"cards\",\"items\":["
                     "{\"name\":\"Inside\",\"v\":21.4,\"u\":\"°C\"},"
                     "{\"name\":\"Humidity\",\"v\":45,\"u\":\"%\",\"st\":\"ok\"},"
                     "{\"name\":\"Front door\",\"v\":\"closed\",\"st\":\"ok\"}]}");
     }},
    // Two values: one line of cards in the middle.
    {"widgets-cards-two-uk", [](Settings& s) { show(s, kWidgetsPageMask); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"Роутер\",\"ttl\":180,\"layout\":\"cards\",\"items\":["
                     "{\"name\":\"Пінг\",\"v\":15,\"u\":\"мс\"},"
                     "{\"name\":\"Wi-Fi\",\"v\":28}]}");
     }},
    // Old values of this layout are the grey rows.
    {"widgets-cards-old-uk", [](Settings& s) { show(s, kWidgetsPageMask); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"Proxmox\",\"ttl\":30,\"keep\":600,\"layout\":\"cards\",\"items\":["
                     "{\"name\":\"CPU\",\"v\":42,\"u\":\"%\"},"
                     "{\"name\":\"Пам'ять\",\"v\":64,\"u\":\"%\"}]}");
     }},
    // Sent with "ttl":30 and "keep":600: a minute later they are old.
    {"widgets-old-uk", [](Settings& s) { show(s, kWidgetsPageMask); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"ДБЖ\",\"ttl\":30,\"keep\":600,\"items\":["
                     "{\"name\":\"Батарея\",\"v\":92,\"u\":\"%\",\"st\":\"ok\"},"
                     "{\"name\":\"Навантаження\",\"v\":null,\"u\":\"%\"}]}");
     }},
    // ---- screens the owner builds (src/MiniOwnScreen.h) ----
    {"own-home-uk", [](Settings& s) {
       ownScreen(s, "Дім|c30|d11|w20Надворі|n1420270101До Нового року");
     }},
    // Values of the home server: with its own name, a text of the owner, a
    // warning and one that did not come.
    {"own-values-ru", [](Settings& s) { ownScreen(s, "Сервер|330Заряд|120|220|420Сеть", "ru"); },
     nullptr, [](MiniMode&, const Settings&) {
       widgetsScreen("{\"title\":\"UPS\",\"ttl\":600,\"items\":["
                     "{\"name\":\"Процессор\",\"v\":37,\"u\":\"%\"},"
                     "{\"name\":\"Диск\",\"v\":91,\"u\":\"%\",\"hi\":80},"
                     "{\"name\":\"Батарея\",\"v\":98.5,\"u\":\"%\"}]}");
     }},
    // A minute later the values are old, then gone.
    {"own-values-gone", [](Settings& s) { ownScreen(s, "|130Battery|220Load", "en"); },
     nullptr, [](MiniMode& m, const Settings& s) {
       widgetsScreen("{\"title\":\"UPS\",\"ttl\":10,\"items\":["
                     "{\"name\":\"B\",\"v\":92,\"u\":\"%\"},{\"name\":\"L\",\"v\":120,\"u\":\"W\"}]}");
       m.service(s);
     }},
    // All sizes and colours, a text too long for its size, the day itself
    // and a date in the past.
    {"own-texts-en", [](Settings& s) {
       ownScreen(s, "Texts|t23Good morning|t14A long text gets smaller letters|n2520261216Today|"
                    "n1120261201Moved in|c22Now", "en");
     }},
    // Nothing is known yet: dashes, never old or made up values.
    {"own-unknown-uk", [](Settings& s) {
       ownScreen(s, "Дім|c30|d10|w30|n1020270101Свято");
       world.clockSet = false;
       world.weatherSeen = false;
     }},
    // The Wi-Fi and the age of the data, with their own names and with a
    // text of the owner.
    {"own-panel-uk", [](Settings& s) {
       ownScreen(s, "Панель|r23|A20|W20|S20|W11Прогноз");
       s.clock.miniScreens |= kWeatherPageMask | kVoltagePageMask;   // so both are asked
       strlcpy(s.clock.miniShellyHost, "192.168.1.60", sizeof(s.clock.miniShellyHost));
     }},
    // No good answer since the start is not "just now", and a source that is
    // not in use says so.
    {"own-panel-never-en", [](Settings& s) {
       ownScreen(s, "Panel|r23|A20|W20|S20", "en");
       s.clock.miniScreens |= kWeatherPageMask;
       world.alertSeen = world.weatherSeen = false;
     }},
    // The network went away three hours ago: old data is yellow.
    {"own-panel-old-ru", [](Settings& s) {
       ownScreen(s, "Панель|r30|A20|W20", "ru");
       s.clock.miniScreens |= kWeatherPageMask;
       world.wifi = false;
       world.alert = Alert::Unknown;
       world.alertFailsFrom = kStartMillis - 3 * 3600 * 1000;
       world.weatherAt = kStartMillis - 190 * 60 * 1000;
       world.weatherFresh = false;
       world.weatherFails = true;
     }},
    {"own-alert", [](Settings& s) {
       ownScreen(s, "Дім|c30|t25Дім");
       kyivAlert(Ballistic);
     }},
    {"own-alert-colour-uk", [](Settings& s) {
       ownScreen(s, "Дім|c31|t25Червоний|w23");
       s.clock.miniAlertPriority = false;
       kyivAlert(Missile);
     }},
    // ---- alerts ----
    {"alert-kyiv-ballistic-uk", [](Settings& s) {
       show(s, kTimePageMask);
       kyivAlert(Ballistic);
     }},
    {"alert-kyiv-missiles-drones-en", [](Settings& s) {
       show(s, kTimePageMask, "en");
       kyivAlert(Missile | Drone);
     }},
    {"alert-kyiv-stale-ru", [](Settings& s) {
       show(s, kTimePageMask, "ru");
       kyivAlert(Missile);
       world.alert = Alert::StaleActive;
     }},
    {"alert-footer-on-clock", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniAlertPriority = false;   // the clock stays, coloured by the alert
       kyivAlert(Missile);
     }},
    {"alert-frame-on-weather", [](Settings& s) {
       show(s, kWeatherPageMask);
       s.clock.miniForecastDays = 3;
       s.clock.miniAlertPriority = false;
       s.clock.miniAlertFrame = true;
       kyivAlert(Drone);
     }},
    {"alert-region-drones-district", [](Settings& s) {
       show(s, kTimePageMask);
       kharkivAlert(s, RegionalDisplay::ReportedActive, Drone);
       strlcpy(s.clock.miniDistrictKey, "харківський", sizeof(s.clock.miniDistrictKey));
       strlcpy(s.clock.miniDistrictName, "Харківський", sizeof(s.clock.miniDistrictName));
     }},
    {"alert-region-nearest-target", [](Settings& s) {
       show(s, kTimePageMask);
       kharkivAlert(s, RegionalDisplay::ReportedActive, Drone | Missile);
       world.nearest = {Drone, 23, 1, true};   // 23 km to the north-east, coming closer
     }},
    {"alert-region-yellow-en", [](Settings& s) {
       show(s, kTimePageMask, "en");
       kharkivAlert(s, RegionalDisplay::ReportedWarning, 0);
     }},
    // The longest name: it moves to the right, away from the dot.
    {"region-long-district", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniAlertRegion = 18;
       strlcpy(s.clock.miniDistrictKey, "білгород-дністровський", sizeof(s.clock.miniDistrictKey));
       strlcpy(s.clock.miniDistrictName, "Білгород-Дністровський",
               sizeof(s.clock.miniDistrictName));
     }},
    {"alert-region-footer-power", [](Settings& s) {
       powerScreen(s, PowerLayout::Bands, "uk");
       s.clock.miniAlertPriority = false;
       kharkivAlert(s, RegionalDisplay::ReportedActive, Ballistic);
     }},
    {"alert-test-uk", [](Settings& s) { show(s, kTimePageMask); },
     nullptr, [](MiniMode& m, const Settings&) { m.showTestAlert(120); }},
#if USP_ROUND_SCREEN
    // ---- only on the round glass (src/MiniRound.h) ----
    {"round-hands-uk", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniClockFace = uint8_t(ClockFace::Hands);
     }, nullptr, nullptr, 95},   // the three hands apart
    {"round-hands-curfew-second-city-ru", [](Settings& s) {
       show(s, kTimePageMask, "ru");
       s.clock.miniClockFace = uint8_t(ClockFace::Hands);
       s.clock.miniCurfewOn = true;
       s.clock.miniCurfewStartMin = 0;
       s.clock.miniCurfewEndMin = 23 * 60;
       secondClock(s);
     }},
    {"round-hands-no-time", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniClockFace = uint8_t(ClockFace::Hands);
       world.clockSet = false;
     }},
    {"round-alert-region-all-causes", [](Settings& s) {
       show(s, kTimePageMask);
       kharkivAlert(s, RegionalDisplay::ReportedActive, Ballistic | Missile | Bomb | Mig | Drone);
       world.nearest = {Ballistic, 123, 3, false};
     }},
#endif
    // ---- the timer (src/MiniTimer.h) ----
    {"timer-uk", [](Settings& s) { show(s, kTimePageMask); },
     nullptr, [](MiniMode& m, const Settings&) { timer(m, 10); }},
    // From 1:00:30 to 59:29: the digits change their size on the way.
    {"timer-last-hour-en", [](Settings& s) { show(s, kTimePageMask, "en"); },
     nullptr, [](MiniMode& m, const Settings&) {
       timer(m, 61);
       wait(30);
     }},
    {"timer-hours-ru", [](Settings& s) { show(s, kTimePageMask, "ru"); },
     nullptr, [](MiniMode& m, const Settings&) { timer(m, 180); }},
    // Four rounds: the second one, then the break after it.
    {"timer-round-uk", [](Settings& s) { show(s, kTimePageMask); },
     nullptr, [](MiniMode& m, const Settings&) {
       timer(m, 25, 4);
       wait(35 * 60);
     }},
    {"timer-break-uk", [](Settings& s) { show(s, kTimePageMask); },
     nullptr, [](MiniMode& m, const Settings&) {
       timer(m, 25, 4);
       wait(54 * 60 + 30);
     }},
    {"timer-done-uk", [](Settings& s) { show(s, kTimePageMask); },
     nullptr, [](MiniMode& m, const Settings& s) {
       timer(m, 10);
       m.service(s);
       wait(9 * 60);
     }},
    // Started again while it is on the screen, with one round instead of
    // four: the title of the first timer does not stay.
    {"timer-restart", [](Settings& s) { show(s, kTimePageMask); },
     nullptr, [](MiniMode& m, const Settings& s) {
       timer(m, 10, 4);
       m.service(s);
       timer(m, 10);
     }},
    // A minute after its end the timer leaves no trace.
    {"timer-over", [](Settings& s) { show(s, kTimePageMask); },
     nullptr, [](MiniMode& m, const Settings& s) {
       wait(-10 * 60);
       timer(m, 10);
       m.service(s);
       wait(10 * 60);
     }},
    // Alerts come first: the pictures are those of the alert cases, and
    // without the priority screen the timer has the colour of the alert.
    {"timer-alert", [](Settings& s) {
       show(s, kTimePageMask);
       kyivAlert(Ballistic);
     }, nullptr, [](MiniMode& m, const Settings&) { timer(m, 10); }},
    {"timer-then-alert", [](Settings& s) { show(s, kTimePageMask); },
     nullptr, [](MiniMode& m, const Settings& s) {
       timer(m, 10);
       m.service(s);   // the timer is on the screen
       kyivAlert(Ballistic);   // and the alert begins
     }},
    {"timer-test-alert", [](Settings& s) { show(s, kTimePageMask); },
     nullptr, [](MiniMode& m, const Settings&) {
       timer(m, 10);
       m.showTestAlert(120);
     }},
    {"timer-on-alert-colour", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniAlertPriority = false;
       kyivAlert(Missile);
     }, nullptr, [](MiniMode& m, const Settings&) { timer(m, 10); }},
    // ---- energy saving (src/MiniSaving.h) ----
    // The clock loses its seconds at night and on a low battery.
    {"saving-battery-clock-uk", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniSaveBattery = 30;
     }, nullptr, [](MiniMode& m, const Settings&) { upsCharge(m, 20); }},
    {"saving-night-clock", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniSaveNight = world.night = true;
     }},
    // No saving: the battery is charged, or the owner did not ask for it.
    {"saving-battery-charged", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniSaveBattery = 30;
     }, nullptr, [](MiniMode& m, const Settings&) { upsCharge(m, 80); }},
    {"saving-not-asked", [](Settings& s) {
       show(s, kTimePageMask);
       world.night = true;
     }, nullptr, [](MiniMode& m, const Settings&) { upsCharge(m, 20); }},
    // Alerts look exactly as without saving, the seconds included.
    {"saving-alert", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniSaveNight = world.night = true;
       kyivAlert(Ballistic);
     }},
    {"saving-alert-footer", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniSaveNight = world.night = true;
       s.clock.miniAlertPriority = false;
       kyivAlert(Missile);
     }},
    {"saving-test-alert", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniSaveNight = world.night = true;
     }, nullptr, [](MiniMode& m, const Settings&) { m.showTestAlert(120); }},
    // ---- New Year look of the clock screen (src/MiniNewYear.h) ----
    {"new-year-eve-uk", [](Settings& s) {
       show(s, kTimePageMask);
       world.now = kNewYear - 9 * 3600 - 35 * 60;   // 31.12.2026 14:25
     }},
    // The last second of the year; the seconds stand beside the clock.
    // The flip cards must leave the trees and the garland whole.
    {"new-year-eve-flip", [](Settings& s) {
       show(s, kTimePageMask);
       flipClock(s, 2);
       world.now = kNewYear - 9 * 3600 - 35 * 60;   // 31.12.2026 14:25
     }},
    {"new-year-eve-last-second-en", [](Settings& s) {
       show(s, kTimePageMask, "en");
       s.clock.miniSecondsPosition = uint8_t(SecondsPosition::LowerRight);
       world.now = kNewYear - 60;
     }, nullptr, nullptr, 59},
    // The greeting comes at 00:00:00 over the clock ...
    {"new-year-midnight-uk", [](Settings& s) {
       show(s, kTimePageMask);
       world.now = kNewYear - 1;
     }, nullptr, nullptr, 1},
    // ... and over any other screen.
    {"new-year-midnight-over-weather-ru", [](Settings& s) {
       show(s, kWeatherPageMask, "ru");
       world.now = kNewYear - 30;
     }, nullptr, nullptr, 3629},                    // 00:59:59, its last second
    // At 01:00 the greeting stays, the fireworks go.
    {"new-year-day-uk", [](Settings& s) {
       show(s, kTimePageMask);
       world.now = kNewYear + 3600 - 1;
     }, nullptr, nullptr, 1},
    // The date line follows the weather there too.
    {"new-year-day-en", [](Settings& s) {
       show(s, kTimePageMask, "en");
       world.now = kNewYear + 12 * 3600;
     }, [] { world.weatherFresh = false; }},
    // From 01:00 on the other screens take their turns as usual.
    {"new-year-day-weather-uk", [](Settings& s) {
       show(s, kWeatherPageMask);
       world.now = kNewYear + 12 * 3600;
     }},
    {"new-year-day-second-city-ru", [](Settings& s) {
       show(s, kTimePageMask, "ru");
       s.clock.miniTimeFormat = 1;
       s.clock.miniDateFormat = 0;
       strlcpy(s.clock.clock2Label, "ВАРШАВА", sizeof(s.clock.clock2Label));
       strlcpy(s.clock.clock2Posix, kWarsaw, sizeof(s.clock.clock2Posix));
       world.now = kNewYear + 12 * 3600;
     }},
    {"new-year-over-uk", [](Settings& s) {
       show(s, kTimePageMask);
       world.now = kNewYear + 86400 - 1;            // 1 January, 23:59:59
     }, nullptr, nullptr, 1},
    // Nothing of it with an alert, the test alert or an unknown time.
    {"new-year-alert", [](Settings& s) {
       show(s, kTimePageMask);
       world.now = kNewYear - 9 * 3600 - 35 * 60;
     }, [] { kyivAlert(Ballistic); }},
    {"new-year-midnight-alert", [](Settings& s) {
       show(s, kTimePageMask);
       world.now = kNewYear - 60;
       kyivAlert(Ballistic);
     }},
    {"new-year-test-alert", [](Settings& s) {
       show(s, kTimePageMask);
       world.now = kNewYear - 9 * 3600 - 35 * 60;
     }, nullptr, [](MiniMode& m, const Settings&) { m.showTestAlert(120); }},
    {"new-year-alert-frame", [](Settings& s) {
       show(s, kTimePageMask);
       s.clock.miniAlertPriority = false;
       s.clock.miniAlertFrame = true;               // the clock stays, with a frame
       world.now = kNewYear - 9 * 3600 - 35 * 60;
     }, [] { kyivAlert(Ballistic); }},
    {"new-year-no-time", [](Settings& s) {
       show(s, kTimePageMask);
       world.now = kNewYear;
       world.wifi = false;
       world.clockSet = false;
       world.weatherSeen = false;
       world.alert = Alert::Unknown;
     }},
    // ---- messages ----
    {"notice-uk", [](Settings& s) { show(s, kTimePageMask); }, nullptr,
     [](MiniMode& m, const Settings&) {
       m.showNotice("Перевірка: повідомлення з веб-сторінки панелі", 120);
     }},
    // A message gives way to the test alert and to a real alert at once:
    // both pictures must be exactly those of the alert cases (SAME_AS in
    // tests/test_screens.py).
    {"notice-then-test-alert", [](Settings& s) { show(s, kTimePageMask); }, nullptr,
     [](MiniMode& m, const Settings& s) {
       m.showNotice("Прання завершено", 120);
       m.service(s);   // the message is on the screen
       m.showTestAlert(120);
     }},
    {"notice-then-alert", [](Settings& s) { show(s, kTimePageMask); }, nullptr,
     [](MiniMode& m, const Settings& s) {
       m.showNotice("Прання завершено", 120);
       m.service(s);   // the message is on the screen
       kyivAlert(Ballistic);   // and the alert begins
     }},
    {"update-reminder-en", [](Settings& s) {
       show(s, kTimePageMask, "en");
       world.updateVersion = "0.9.1";
     }, nullptr, nullptr, 5},   // the reminder stays for 8 seconds
#if USP_SQUARE_SCREEN
    // ---- only on the square glass: full-screen flip clock, a long alert,
    // the clock at night and the battery ----
    {"square-flip-uk", [](Settings& s) { show(s, kTimePageMask); flipClock(s, 0); }},
    {"square-flip-seconds", [](Settings& s) { show(s, kTimePageMask); flipClock(s, 1); }},
    {"square-flip-no-time", [](Settings& s) {
       show(s, kTimePageMask);
       flipClock(s, 1);
       world.clockSet = false;
     }},
    {"square-night-uk", [](Settings& s) { show(s, kTimePageMask); world.night = true; }},
    {"square-alert-long-uk", [](Settings& s) {
       show(s, kTimePageMask | kAlertMapPageMask);
       usualAlerts();
       usualThreats(s);
       kyivAlert(Ballistic);
     }, nullptr, nullptr, 100},
    {"square-alert-long-en", [](Settings& s) {
       show(s, kTimePageMask | kAlertMapPageMask, "en");
       usualAlerts();
       usualThreats(s);
       kyivAlert(Missile | Drone);
     }, nullptr, nullptr, 100},
    {"square-battery-low-ru", [](Settings& s) {
       show(s, kTimePageMask, "ru");
       input.battery = {true, false, false, 12, 3500};
     }},
#endif
};

// ---- start-up, setup and fault screens (src/Gfx.cpp) --------------------
/** One screen that the firmware draws whole, outside the panel pages. */
struct StatusCase {
  const char* name;
  void (*draw)();
};

// The version and the start of the commit, as the setup screen shows them.
// Fixed here, so a new release does not change the pictures.
const char* const kBuild = "0.9.0 3b6cf4ad9edb";

const StatusCase kStatusCases[] = {
    {"start-version", [] { gfxBoot("USP Mini", "0.9.0"); }},
    {"start-joining-wifi", [] { gfxBoot("USP Mini", "WiFi: HomeNet"); }},
    // The panel's own open network: the QR code to join it.
    {"setup-qr", [] { gfxApInfo("USP-mini-Setup", "", "192.168.4.1", "", kBuild); }},
    {"setup-qr-join-failed", [] {   // too long: only the reason is shown
       gfxApInfo("USP-mini-Setup", "", "192.168.4.1",
                 "My-Home-Network-5G-Extended: wrong password? (15)", kBuild);
     }},
    // A network name and password of the owner: written out, no QR code.
    {"setup-own-password", [] {
       gfxApInfo("USP-mini-Kitchen", "kitchen-2026", "192.168.4.1",
                 "HomeNet: network not found (201)", kBuild);
     }},
    {"setup-open-own-name", [] { gfxApInfo("Panel-Office", "", "192.168.4.1"); }},
    {"connected", [] { gfxStaInfo("HomeNet", "192.168.1.57", "usp-mini"); }},
    {"settings-damaged", [] { gfxMessage("CONFIG OFF", "Service required", C_RED); }},
    {"crash", [] { gfxCrash("0x40212a3c", "0x00000000", "192.168.1.57"); }},
};

// ---- drawing and saving -------------------------------------------------
/** A copy of the picture on the panel. */
std::vector<uint16_t> picture() {
  const uint16_t* p = gfxDev()->pixels;
  return std::vector<uint16_t>(p, p + Arduino_GFX::kWidth * Arduino_GFX::kHeight);
}

/** Write `pixels` as <folder>/<name><suffix>.ppm (RGB, 8 bits a colour). */
bool save(const std::vector<uint16_t>& pixels, const char* folder, const char* name,
          const char* suffix) {
  const std::string path = std::string(folder) + "/" + name + suffix + ".ppm";
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) {
    std::printf("FAIL %s: cannot write %s\n", name, path.c_str());
    return false;
  }
  const bool written = writePpm(pixels.data(), f);
  return std::fclose(f) == 0 && written;
}

/** Points where `a` and `b` differ; `first` gets the first of them. */
int differences(const std::vector<uint16_t>& a, const std::vector<uint16_t>& b, int& first) {
  int count = 0;
  first = -1;
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i] == b[i]) continue;
    if (!count) first = int(i);
    ++count;
  }
  return count;
}

/** Start the panel `m` with the settings and data of a case, and draw the
 *  screen twice, as the panel does (see the top). */
void startCase(const Case& c, Settings& s, MiniMode& m) {
  pc = {};
#if USP_SQUARE_SCREEN
  input = FakeInput();
#endif
  world = FakeWorld();
  uspmini::miniClient = uspmini::MiniClient();   // no data left from the last case
  hostMillis = kStartMillis;
  s.setDefaults();
  c.setup(s);
  world.zone = s.clock.tzPosix;
  gfxApplyColors(s);
  if (c.before) c.before(m, s);
  m.service(s);
  wait(c.step);
  if (c.later) c.later();
  m.service(s);
}

/** True when the last case drew no point outside the screen. */
bool stayedInside(const char* name) {
  const unsigned outside = gfxDev()->outside;
  gfxDev()->outside = 0;
  if (outside) std::printf("FAIL %s: %u points outside the screen\n", name, outside);
  return !outside;
}

/** Draw one case, save its picture and check the full repaint. */
bool drawCase(const Case& c, const char* folder) {
  Settings s;
  MiniMode m;
  startCase(c, s, m);
  const std::vector<uint16_t> drawn = picture();
  m.invalidate(s);   // the same moment, the whole screen drawn again
  m.service(s);
  int first = 0;
  const int changed = differences(drawn, picture(), first);
  if (!save(drawn, folder, c.name, "")) return false;
  if (!changed) return true;
  std::printf("FAIL %s: drawn again, %d points differ (first at x=%d y=%d)\n", c.name,
              changed, first % Arduino_GFX::kWidth, first / Arduino_GFX::kWidth);
  save(picture(), folder, c.name, ".repaint");
  return false;
}

/** The signs go away when the targets are too old, while the levels stay.
 *  The very same targets, sent again, bring the same map back. */
bool checkSignsComeBack() {
  world = FakeWorld();
  miniClient = MiniClient();
  hostMillis = kStartMillis;
  Settings s;
  s.setDefaults();
  show(s, kAlertMapPageMask);
  usualAlerts();
  usualThreats(s);
  MiniMode mode;
  // The map without the title and the bottom line, whose times go on.
  auto map = [&]() {
    mode.service(s);
    const std::vector<uint16_t> all = picture();
    return std::vector<uint16_t>(all.begin() + 26 * Arduino_GFX::kWidth,
                                 all.begin() + 180 * Arduino_GFX::kWidth);
  };
  mode.invalidate(s);
  const std::vector<uint16_t> before = map();
  onlyLevelsCome(180);
  if (map() != before) return false;   // four minutes old: still shown
  onlyLevelsCome(60);
  if (map() == before || !miniClient.alertMapFresh()) return false;
  world.kindsAt = millis();
  return map() == before;
}

/** The bottom line without an alert: the coloured dot, "NEPTUN" and the
 *  place. Every region, and the districts with the longest names, must stay
 *  clear of the dot and of the right edge of the card. */
bool checkPlaceBesideDot() {
  world = FakeWorld();
  miniClient = MiniClient();
  hostMillis = kStartMillis;
  Settings s;
  s.setDefaults();
  show(s, kTimePageMask);
  MiniMode mode;
  // True when columns `from`..`to` have one colour beside the letters.
  auto empty = [](const std::vector<uint16_t>& all, int from, int to) {
    const uint16_t card = all[222 * Arduino_GFX::kWidth + from];
    for (int y = 222; y <= 230; ++y)
      for (int x = from; x <= to; ++x)
        if (all[y * Arduino_GFX::kWidth + x] != card) return false;
    return true;
  };
  auto clear = [&](uint16_t region, const char* district) {
    s.clock.miniAlertRegion = region;
    strlcpy(s.clock.miniDistrictKey, district, sizeof(s.clock.miniDistrictKey));
    strlcpy(s.clock.miniDistrictName, district, sizeof(s.clock.miniDistrictName));
    mode.invalidate(s);
    mode.service(s);
    const std::vector<uint16_t> all = picture();
    if (empty(all, 24, 26) && empty(all, 227, 228)) return true;
    std::fprintf(stderr, "FAIL the place touches the dot or the edge: %u %s\n",
                 unsigned(region), district);
    return false;
  };
  bool good = clear(31, "") && clear(9999, "");
  for (uint16_t region = 3; region <= 28; ++region) good = clear(region, "") && good;
  good = clear(18, "Білгород-Дністровський") && good;
  good = clear(3, "Кам'янець-Подільський") && good;
  return clear(13, "Івано-Франківський") && good;
}

/** A settings save reconfigures feeds. Idle turns still poll the network. */
bool checkFeedSettings() {
  world = FakeWorld();
  miniClient = MiniClient();
  hostMillis = kStartMillis;
  Settings s;
  s.setDefaults();
  show(s, kTimePageMask);
  s.clock.miniAlertsOn = true;
  MiniMode mode;
  for (int turn = 0; turn < 10; ++turn) mode.service(s);
  if (world.feedConfigurations != 1 || world.serviceCalls != 10 ||
      !miniClient.alertsEnabled()) return false;
  s.clock.miniAlertsOn = false;
  mode.invalidate(s);
  mode.service(s);
  mode.service(s);
  return world.feedConfigurations == 2 && world.serviceCalls == 12 &&
         !miniClient.alertsEnabled();
}

/** The clock on flip cards at 14:25:59, one second before they turn. */
void beforeTurn(MiniMode& m, Settings& s) {
  world = FakeWorld();
  miniClient = MiniClient();
  hostMillis = kStartMillis;
  s.setDefaults();
  show(s, kTimePageMask);
  flipClock(s, 2);
  world.zone = s.clock.tzPosix;
  world.now += 59;
  m.service(s);
}

/** Pictures of the cards while they turn, in steps of 20 ms; ends with the
 *  standing cards. */
std::vector<std::vector<uint16_t>> turnPictures(MiniMode& m, const Settings& s) {
  std::vector<std::vector<uint16_t>> seen;
  ++world.now;
  for (int ms = 0; ms < 500; ms += 20) {
    m.service(s);
    if (seen.empty() || picture() != seen.back()) seen.push_back(picture());
    hostMillis += 20;
  }
  return seen;
}

/** The flip cards turn once at a new minute, leave nothing behind, turn at
 *  once when an alert check is near, and give way to an alert half way. */
bool checkFlipTurn() {
  Settings s;
  MiniMode turning;
  beforeTurn(turning, s);
  const auto pictures = turnPictures(turning, s);
  turning.invalidate(s);
  turning.service(s);
  const bool turned = pictures.size() == kFlipSteps + 1u && picture() == pictures.back();

  MiniMode busy;   // the panel is held up in the middle of the turn
  beforeTurn(busy, s);
  ++world.now;
  busy.service(s);
  wait(1);
  busy.service(s);
  const std::vector<uint16_t> late = picture();
  busy.invalidate(s);
  busy.service(s);
  const bool caughtUp = picture() == late;

  MiniMode waiting;
  beforeTurn(waiting, s);
  world.alertCheckSoon = true;
  const bool atOnce = turnPictures(waiting, s).size() == 1;

  MiniMode alerted;
  beforeTurn(alerted, s);
  ++world.now;
  alerted.service(s);
  hostMillis += 100;
  kyivAlert(Missile);
  alerted.service(s);
  const bool gaveWay = alerted.page() == Page::Alert;
  const std::vector<uint16_t> alarm = picture();
  alerted.invalidate(s);
  alerted.service(s);
  const bool whole = picture() == alarm;
  if (!turned) std::printf("FAIL flip cards: %u pictures\n", unsigned(pictures.size()));
  if (!caughtUp || !atOnce || !gaveWay || !whole)
    std::printf("FAIL flip cards: late %d, at once %d, alert %d %d\n", caughtUp, atOnce, gaveWay, whole);
  return turned && caughtUp && atOnce && gaveWay && whole;
}

/** Start the weather screen; `change` may set something else first. */
void startWeather(MiniMode& m, Settings& s, uint8_t code, void (*change)(Settings&) = nullptr) {
  world = FakeWorld();
  miniClient = MiniClient();
  hostMillis = kStartMillis;   // the first step of the movement
  s.setDefaults();
  movingWeather(s, code);
  if (change) change(s);
  m.service(s);
}

/** Pictures of the screen during one round of the movement, `hostMillis` is
 *  then at its start again. */
std::vector<std::vector<uint16_t>> motionPictures(MiniMode& m, const Settings& s) {
  std::vector<std::vector<uint16_t>> seen;
  for (int step = 0; step < kWeatherSteps; ++step) {
    m.service(s);
    seen.push_back(picture());
    hostMillis += kWeatherStepMs;
  }
  return seen;
}

/** True when nothing moves on the weather screen after `change`. */
bool weatherStands(void (*change)(Settings&)) {
  Settings s;
  MiniMode m;
  startWeather(m, s, 61, change);
  const std::vector<uint16_t> first = picture();
  for (const auto& p : motionPictures(m, s))
    if (p != first) return false;
  return true;
}

/** True when only the 40 x 40 points of the weather picture move, and the
 *  whole screen drawn again at the same moment looks the same. */
bool weatherMovesInPlace(uint8_t code) {
  Settings s;
  MiniMode m;
  startWeather(m, s, code);
  const std::vector<std::vector<uint16_t>> seen = motionPictures(m, s);
  bool moved = false;
  for (const auto& p : seen)
    for (int i = 0; i < int(p.size()); ++i) {
      if (p[i] == seen[0][i]) continue;
      moved = true;
      const int x = i % Arduino_GFX::kWidth - 20, y = i / Arduino_GFX::kWidth - 61;
      if (x < 0 || y < 0 || x >= kWeatherPicture || y >= kWeatherPicture) return false;
    }
  hostMillis += 5 * kWeatherStepMs;
  m.service(s);
  const std::vector<uint16_t> later = picture();
  m.invalidate(s);
  m.service(s);
  return moved && picture() == later;
}

/** The moving cloud in its usual place looks like the still picture. */
bool movingCloudLooksStill() {
  Settings s;
  MiniMode moving, still;
  startWeather(moving, s, 3);
  const std::vector<std::vector<uint16_t>> seen = motionPictures(moving, s);
  startWeather(still, s, 3, [](Settings& o) { o.clock.miniWeatherMotion = false; });
  const std::vector<uint16_t> usual = picture();
  for (const auto& p : seen)
    if (p == usual) return true;
  return false;
}

/** A full repaint just before an alert check draws only the still picture;
 *  the movement goes on after the check. */
bool repaintLeavesTimeForAlertCheck() {
  Settings s;
  MiniMode still, moving;
  startWeather(still, s, 71, [](Settings& o) { o.clock.miniWeatherMotion = false; });
  const std::vector<uint16_t> usual = picture();   // one large snowflake
  startWeather(moving, s, 71);
  const bool moved = picture() != usual;
  hostMillis += 5 * kWeatherStepMs;
  world.alertCheckSoon = true;
  moving.invalidate(s);
  moving.service(s);
  const bool stood = picture() == usual;
  world.alertCheckSoon = false;
  hostMillis += kWeatherStepMs;
  moving.service(s);
  return moved && stood && picture() != usual;
}

/** The moving weather picture: what moves, and when it stands still. */
bool checkWeatherMotion() {
  bool passed = movingCloudLooksStill();
  if (!passed) std::printf("FAIL moving weather: the cloud has another shape\n");
  if (!repaintLeavesTimeForAlertCheck()) {
    std::printf("FAIL moving weather: a repaint just before an alert check\n");
    passed = false;
  }
  for (uint8_t code : {0, 1, 3, 45, 51, 61, 71, 95}) {
    const bool ok = weatherMovesInPlace(code);
    if (!ok) std::printf("FAIL moving weather: code %d\n", code);
    passed = passed && ok;
  }
  const struct { const char* name; void (*change)(Settings&); } stands[] = {
      {"switched off", [](Settings& s) { s.clock.miniWeatherMotion = false; }},
      {"unknown weather", [](Settings&) { world.weather.code = 42; }},
      {"old weather", [](Settings&) { world.weatherFresh = false; }},
      {"alert check soon", [](Settings&) { world.alertCheckSoon = true; }},
      {"energy saving", [](Settings& s) { s.clock.miniSaveNight = world.night = true; }},
      {"alert in the frame", [](Settings& s) {
         s.clock.miniAlertFrame = true;
         s.clock.miniAlertPriority = false;
         s.clock.miniAlertDuration = false;   // its seconds change
         kyivAlert(Missile);
       }},
  };
  for (const auto& c : stands) {
    const bool ok = weatherStands(c.change);
    if (!ok) std::printf("FAIL moving weather: %s\n", c.name);
    passed = passed && ok;
  }
  return passed;
}

/** The screen shown after `seconds` more. */
Page pageAfter(MiniMode& m, const Settings& s, int seconds) {
  wait(seconds);
  m.service(s);
  return m.page();
}

/** What a running timer gives way to: the alert screen, also when it only
 *  has its turn in the rotation, and a screen the owner asked for. */
bool checkTimerOrder() {
  world = FakeWorld();
  miniClient = MiniClient();
  hostMillis = kStartMillis;
  Settings s;
  s.setDefaults();
  show(s, kTimePageMask | kDiagPageMask);
  s.clock.miniRotateSec = 10;
  s.clock.miniAlertPriority = false;
  s.clock.miniAlertInRotation = true;
  MiniMode m;
  m.service(s);
  timer(m, 30);
  if (pageAfter(m, s, 1) != Page::Timer || pageAfter(m, s, 15) != Page::Timer) return false;
  m.showPage(Page::Diag);   // for one turn, then the timer is back
  if (pageAfter(m, s, 0) != Page::Diag || pageAfter(m, s, 9) != Page::Diag ||
      pageAfter(m, s, 1) != Page::Timer) return false;
  kyivAlert(Missile);
  bool alert = false, timerToo = false;
  for (int i = 0; i < 40; ++i) {
    const Page page = pageAfter(m, s, 1);
    alert = alert || page == Page::Alert;
    timerToo = timerToo || page == Page::Timer;
    if (page != Page::Alert && page != Page::Timer) return false;
  }
  m.startTimer(TimerPlan());   // stopped
  world.alert = Alert::Clear;
  return alert && timerToo && pageAfter(m, s, 0) != Page::Timer;
}

/** Draw one start-up, setup or fault screen with the usual colours and save it. */
bool drawStatusCase(const StatusCase& c, const char* folder) {
  Settings s;
  s.setDefaults();
  gfxApplyColors(s);   // no colour gains left from the last case
  c.draw();
  return save(picture(), folder, c.name, "");
}

/** A reminder that is due during an alert comes after it, and only once. */
bool checkReminders() {
  world = FakeWorld();
  uspmini::miniClient = uspmini::MiniClient();
  hostMillis = kStartMillis;
  Settings s;
  s.setDefaults();
  show(s, kTimePageMask);
  world.zone = s.clock.tzPosix;
  gfxApplyColors(s);
  MiniMode mode;
  mode.service(s);
  const auto later = [&](int seconds) { wait(seconds); mode.service(s); return picture(); };
  s.clock.miniEvents = "2026-12-16 14:30 n 4 Tea";   // reminded at 14:26
  kyivAlert(Ballistic);
  later(120);
  world.alert = Alert::Clear;
  later(1);
  const auto reminder = later(10);
  const auto after = later(40);
  mode.invalidate(s);
  mode.service(s);
  // The usual clock is back and stays: the reminder does not come again.
  return reminder != after && picture() == after && later(11) != reminder && later(60) != reminder;
}

/** Check redraw traffic as well as pixels. Rewriting the same glyphs is
 *  invisible in the reference pictures but still occupies the SPI bus. */
bool checkClockWrites() {
  world = FakeWorld();
  uspmini::miniClient = uspmini::MiniClient();
  hostMillis = kStartMillis;
  Settings s;
  s.setDefaults();
  show(s, kTimePageMask);
  s.clock.miniTimeFormat = 1;
  strlcpy(s.clock.clock2Label, "WARSAW", sizeof(s.clock.clock2Label));
  strlcpy(s.clock.clock2Posix, kWarsaw, sizeof(s.clock.clock2Posix));
  world.zone = s.clock.tzPosix;
  gfxApplyColors(s);
  MiniMode mode;
  world.clockSet = false;
  mode.service(s);
  const auto unset = picture();
  gfxDev()->smoothWindows = 0;
  mode.service(s);
  if (gfxDev()->smoothWindows != 0 || picture() != unset) return false;

  world.clockSet = true;
  mode.service(s);
  if (picture() == unset) return false;
  // Start at 14:25:00. Cover every seconds digit and the next minute.
  for (int second = 1; second <= 60; ++second) {
    wait(1);
    gfxDev()->smoothWindows = 0;
    mode.service(s);
    if (second < 60 && gfxDev()->smoothWindows != 3) return false;  // :SS
    const auto incremental = picture();
    mode.invalidate(s);
    mode.service(s);
    if (picture() != incremental) return false;
  }
  world.clockSet = false;
  mode.service(s);
  const auto lost = picture();
  mode.invalidate(s);
  mode.service(s);
  return picture() == lost;
}

/** Walks one panel through the New Year (src/MiniNewYear.h) and reports the
 *  first moment that shows a wrong screen. Only the weather is in the
 *  rotation, so the clock screen can only be there for the fireworks. */
class NewYearWalk {
 public:
  NewYearWalk() {
    world = FakeWorld();
    miniClient = MiniClient();
    hostMillis = kStartMillis;
    pc = {};
    settings_.setDefaults();
    show(settings_, kWeatherPageMask);
    settings_.clock.miniAlertsOn = true;
    gfxApplyColors(settings_);
  }
  Settings& settings() { return settings_; }
  /** One second later, at `offset` seconds from the New Year in Kyiv, the
   *  panel must show `page`, without anything left of the last screen. */
  void expect(const char* what, long offset, Page page) {
    world.now = kNewYear + offset;
    hostMillis += 1000;
    mode_.service(settings_);
    const bool right = mode_.page() == page;
    const std::vector<uint16_t> drawn = picture();
    mode_.invalidate(settings_);
    mode_.service(settings_);
    if (right && picture() == drawn) return;
    std::fprintf(stderr, "FAIL New Year, %s: %s\n", what, right ? "old points left" : "wrong screen");
    passed_ = false;
  }
  bool passed() const { return passed_; }

 private:
  Settings settings_;
  MiniMode mode_;
  bool passed_ = true;
};

/** The fireworks come and go on time, and an alert, the priority PC screen
 *  and a changed clock always win over them. */
bool checkNewYear() {
  NewYearWalk walk;
  walk.expect("23:59:59", -1, Page::Weather);
  walk.expect("00:00:00", 0, Page::Time);

  world.alert = Alert::Active;
  walk.expect("alert begins", 10, Page::Alert);
  world.alert = Alert::StaleActive;
  walk.expect("alert with old data", 11, Page::Alert);
  world.alert = Alert::Clear;
  walk.expect("alert ends", 12, Page::Time);
  world.alert = Alert::Unknown;
  walk.expect("alert state lost", 13, Page::Time);
  world.alert = Alert::Clear;

  walk.settings().aida64.priority = true;
  pc = {{800, 4800, 1080, 1500, 4900, 1610, 420}, 127};
  walk.expect("priority PC screen", 20, Page::Aida64);
  world.alert = Alert::Active;
  walk.expect("alert over the PC screen", 21, Page::Alert);
  world.alert = Alert::Clear;
  pc = {};
  walk.expect("PC readings stop", 22, Page::Time);

  world.clockSet = false;
  walk.expect("clock lost", 30, Page::Weather);
  world.clockSet = true;
  walk.expect("clock set again", 31, Page::Time);
  walk.expect("clock set back before midnight", -3, Page::Weather);
  walk.expect("midnight again", 0, Page::Time);

  walk.expect("00:59:59", 3599, Page::Time);
  walk.expect("01:00:00, the rotation is back", 3600, Page::Weather);
  walk.expect("2 January", 86400, Page::Weather);
  pc = {};
  return walk.passed();
}

/** One panel with the clock pinned, the outage plan and the SvitloBot
 *  screen switched on, and both events chosen (src/MiniScreenEvents.h). */
class EventWalk {
 public:
  EventWalk() {
    world = FakeWorld();
    miniClient = MiniClient();
    hostMillis = kStartMillis;
    pc = {};
    settings_.setDefaults();
    powerScreen(settings_, PowerLayout::Bands, "uk");
    svitlobotScreen(settings_, SvitlobotMode::Host, "uk");
    show(settings_, kTimePageMask | kPowerPageMask | kSvitlobotPageMask);
    settings_.clock.miniAlertsOn = true;
    settings_.clock.miniScreenPlan.pinned = uint8_t(Page::Time);
    settings_.clock.miniScreenPlan.events = kAllEvents;
    gfxApplyColors(settings_);
  }
  /** `seconds` later, drawn every second and with a fresh outage plan, the
   *  panel must show `page`. */
  void expect(const char* what, int seconds, Page page) {
    while (seconds--) {
      wait(1);
      world.power = outagePlan(world.now);
      mode_.service(settings_);
    }
    if (mode_.page() == page) return;
    std::fprintf(stderr, "FAIL events, %s: screen %s\n", what, pageName(mode_.page()));
    passed_ = false;
  }
  MiniMode& mode() { return mode_; }
  Settings& settings() { return settings_; }
  bool passed() const { return passed_; }

 private:
  Settings settings_;
  MiniMode mode_;
  bool passed_ = true;
};

/** Events show their screen for one turn, and never during an alert. */
bool checkEvents() {
  EventWalk walk;
  walk.expect("the pinned clock", 100, Page::Time);
  world.mains = Mains::Off;
  walk.expect("mains lost", 1, Page::Svitlobot);
  walk.expect("one turn", 13, Page::Svitlobot);
  walk.expect("the pinned screen is back", 2, Page::Time);
  world.alert = Alert::Active;
  walk.expect("alert", 60, Page::Alert);
  world.mains = Mains::On;
  walk.expect("mains back during the alert", 60, Page::Alert);
  world.alert = Alert::Clear;
  walk.expect("the event waited for the end", 2, Page::Svitlobot);
  walk.expect("and the clock again", 16, Page::Time);
  walk.expect("quiet", 100, Page::Time);
  walk.mode().showPage(Page::Power);
  world.mains = Mains::Off;
  walk.expect("the owner's choice first", 1, Page::Power);
  world.mains = Mains::On;
  walk.expect("mains back", 400, Page::Time);
  // The plan of the stand-in world: the next outage begins at 21:00.
  const int minute = kyivPowerMinute(int64_t(world.now));
  walk.expect("32 minutes before", (21 * 60 - 32 - minute) * 60 - int(world.now % 60), Page::Time);
  walk.expect("30 minutes before", 121, Page::Power);
  walk.expect("one turn only", 60, Page::Time);
  walk.expect("10 minutes before", 18 * 60, Page::Time);
  walk.expect("once more", 65, Page::Power);
  walk.expect("nothing when it begins", 30 * 60, Page::Time);
  // The next one begins at 2:00 of the next day.
  const int later = kyivPowerMinute(int64_t(world.now));
  walk.expect("32 minutes before the next outage",
              (24 * 60 + 2 * 60 - 32 - later) * 60 - int(world.now % 60), Page::Time);
  walk.expect("30 minutes before the next outage", 121, Page::Power);
  walk.expect("10 minutes before the next outage", 20 * 60, Page::Power);
  return walk.passed();
}

/** An event the owner switches off while it waits is not shown. */
bool checkEventSwitchedOff() {
  EventWalk walk;
  walk.expect("the pinned clock", 100, Page::Time);
  world.alert = Alert::Active;
  walk.expect("alert", 60, Page::Alert);
  world.mains = Mains::Off;
  walk.expect("mains lost during the alert", 60, Page::Alert);
  walk.settings().clock.miniScreenPlan.events = kEventOutage;
  world.alert = Alert::Clear;
  walk.expect("switched off before the alert ended", 2, Page::Time);
  walk.settings().clock.miniScreenPlan.events = kAllEvents;
  walk.expect("switched on again: only new events", 100, Page::Time);
  return walk.passed();
}

/** The timer together with both screens the owner builds: the alert first,
 *  then the timer, a screen asked for only for one turn, then the pinned
 *  screen, and without a pin every screen in its turn. */
bool checkOwnScreensWithTimer() {
  EventWalk walk;
  ClockSettings& clock = walk.settings().clock;
  clock.miniScreens = kTimePageMask | kOwnPageMask;
  clock.miniRotateSec = 15;
  clock.miniOwn[0].layout = "First|c30";
  clock.miniOwn[1].layout = "Second|d20";
  clock.miniScreenPlan.events = 0;
  clock.miniScreenPlan.pinned = uint8_t(Page::Own1);
  walk.expect("the pinned own screen", 100, Page::Own1);
  timer(walk.mode(), 5);
  walk.expect("the timer over the pinned screen", 60, Page::Timer);
  walk.mode().showPage(Page::Own2);
  walk.expect("the other own screen when asked", 1, Page::Own2);
  walk.expect("for one turn", 13, Page::Own2);
  walk.expect("then the timer again", 2, Page::Timer);
  world.alert = Alert::Active;
  walk.expect("the alert over the timer", 60, Page::Alert);
  walk.mode().showPage(Page::Own2);
  walk.expect("and over a screen asked for", 1, Page::Alert);
  world.alert = Alert::Clear;
  walk.expect("the timer after the alert", 20, Page::Timer);
  walk.expect("the pinned screen after the timer", 240, Page::Own1);
  clock.miniScreenPlan.pinned = kNoPin;
  bool first = false, second = false, time = false;
  for (int i = 0; i < 60; ++i) {
    const Page page = pageAfter(walk.mode(), walk.settings(), 1);
    first = first || page == Page::Own1;
    second = second || page == Page::Own2;
    time = time || page == Page::Time;
    if (page == Page::Timer || page == Page::Alert) return false;
  }
  return walk.passed() && first && second && time;
}

/** After the fireworks the rotation goes on with every screen in it. */
bool checkRotationAfterFireworks() {
  world = FakeWorld();
  miniClient = MiniClient();
  hostMillis = kStartMillis;
  Settings s;
  s.setDefaults();
  show(s, kTimePageMask | kWeatherPageMask);
  gfxApplyColors(s);
  MiniMode mode;
  bool weather = false, time = false;
  for (int second = 3590; second < 3720; ++second) {
    world.now = kNewYear + second;
    hostMillis += 1000;
    mode.service(s);
    if (second < 3600 && mode.page() != Page::Time) return false;
    weather = weather || mode.page() == Page::Weather;
    time = time || (second >= 3600 && mode.page() == Page::Time);
  }
  return weather && time;
}

/** Walks one panel through messages that wait for their turn
 *  (src/MiniNoticeQueue.h) and compares what is on the screen. */
class NoticeWalk {
 public:
  NoticeWalk() {
    pc = {};   // no PC readings left from another check: no PC screen
    world = FakeWorld();
    miniClient = MiniClient();
    hostMillis = kStartMillis;
    settings_.setDefaults();
    show(settings_, kTimePageMask);
    settings_.clock.miniAlertsOn = true;
    gfxApplyColors(settings_);
    mode_.service(settings_);
  }
  MiniMode& mode() { return mode_; }
  void send(const char* text, NoticePriority priority = NoticePriority::Normal) {
    Notice notice{};
    strlcpy(notice.text, text, sizeof(notice.text));
    notice.sec = 10;
    notice.ttl = 300;
    notice.priority = priority;
    sent_.push_back(text);
    if (mode_.queueNotice(notice) != NoticeError::None) fail(text, "refused");
  }
  /** A newer version is found; its reminder counts as one more message. */
  void findUpdate() {
    world.updateVersion = "0.9.1";
    mode_.invalidate(settings_);   // the stand-in client looks for it then
    char text[MiniMode::kNoticeSize];
    updateReminderText(Language::Uk, "0.9.1", netIPv4(), text, sizeof(text));
    sent_.push_back(text);
  }
  /** `text` is a message the panel shows by itself. */
  void track(const char* text) { sent_.push_back(text); }
  /** The owner's events are `list`; their reminder has the text `reminder`. */
  void plan(const char* list, const char* reminder) {
    settings_.clock.miniEvents = list;
    sent_.push_back(reminder);
  }
  /** `seconds` later the message `text` must be on the screen; nullptr:
   *  no message, but the screen `page` without anything left of one. */
  void expect(const char* what, int seconds, const char* text, Page page = Page::Time) {
    for (int i = 0; i < seconds; ++i) {
      wait(1);
      mode_.service(settings_);
    }
    mode_.service(settings_);
    const std::vector<uint16_t> drawn = picture();
    if (mode_.page() != page) fail(what, "wrong screen");
    if (text) {
      if (drawn != message(text)) fail(what, "not this message");
      return;
    }
    for (const std::string& one : sent_)
      if (drawn == message(one.c_str())) fail(what, "a message is still there");
    mode_.invalidate(settings_);   // the same moment, all drawn again
    mode_.service(settings_);
    if (picture() != drawn) fail(what, "points of a message left");
  }
  bool passed() const { return passed_; }

 private:
  void fail(const char* what, const char* why) {
    std::fprintf(stderr, "FAIL messages, %s: %s\n", what, why);
    passed_ = false;
  }
  /** The picture of the message `text`; the screen stays as it is. */
  static std::vector<uint16_t> message(const char* text) {
    const std::vector<uint16_t> before = picture();
    const Alert alert = world.alert;
    MiniMode other;
    Settings s;
    s.setDefaults();
    world.alert = Alert::Clear;
    other.showNotice(text, 60);
    other.service(s);
    const std::vector<uint16_t> drawn = picture();
    world.alert = alert;
    std::copy(before.begin(), before.end(), gfxDev()->pixels);
    return drawn;
  }
  Settings settings_;
  MiniMode mode_;
  std::vector<std::string> sent_;
  bool passed_ = true;
};

/** Messages take turns, and an alert, the test alert and a message shown at
 *  once always win over the waiting ones. */
bool checkNotices() {
  NoticeWalk walk;
  walk.send("Washing is done");
  walk.expect("the first message", 0, "Washing is done");
  walk.send("Door is open", NoticePriority::Low);
  walk.send("Water leak", NoticePriority::High);
  walk.expect("a more important one takes over", 3, "Water leak");
  walk.expect("the usual screen after it", 10, nullptr);
  walk.expect("the next one after the pause", 11, "Door is open");

  world.alert = Alert::Active;
  walk.expect("an alert begins", 1, nullptr, Page::Alert);
  walk.send("Window is open");
  walk.expect("nothing is shown during the alert", 20, nullptr, Page::Alert);
  world.alert = Alert::Clear;
  walk.expect("the usual screen after the alert", 1, nullptr);
  walk.expect("then the waiting message", 10, "Window is open");

  walk.mode().showTestAlert(20);
  walk.expect("the test alert", 1, nullptr, Page::Alert);
  walk.expect("the message not seen yet is back", 29, "Window is open");
  walk.mode().showNotice("Shown at once", 5);
  walk.expect("a message shown at once", 1, "Shown at once");
  walk.expect("the usual screen after it", 6, nullptr);
  walk.expect("the waiting message after the pause", 10, "Window is open");

  NoticeWalk quiet;   // without an alert the reminder may come at any time
  quiet.send("Washing is done");
  quiet.expect("the first message again", 0, "Washing is done");
  quiet.send("Door is open");
  quiet.findUpdate();
  quiet.expect("the update reminder does not use the pause", 11, nullptr);
  quiet.expect("the message goes before the reminder", 10, "Door is open");
  return walk.passed() && quiet.passed();
}

/** The reminder of an event (src/MiniEvents.h) waits for the end of the
 *  message on the screen and then goes before the waiting ones. */
bool checkReminderAmongNotices() {
  NoticeWalk walk;   // it is 14:25, the reminder is due at 14:26
  const char* const reminder = "Ср 16.12 14:56\nDentist";
  walk.plan("2026-12-16 14:56 n 30 Dentist", reminder);
  walk.expect("nothing before its time", 55, nullptr);
  walk.send("Washing is done");
  walk.send("Door is open");
  walk.expect("the message stays its time", 9, "Washing is done");
  walk.expect("then the reminder", 2, reminder);
  walk.expect("for 30 seconds", 29, reminder);
  walk.expect("the usual screen after it", 1, nullptr);
  walk.expect("the waiting message after the pause", 10, "Door is open");
  walk.expect("the reminder does not come again", 60, nullptr);
  return walk.passed();
}

/** The message "Updated to ..." (src/MiniNews.h) comes once after an update,
 *  gives way to an alert and comes again only when it was cut short. */
bool checkNews() {
  char text[MiniMode::kNoticeSize];
  newsText(Language::Uk, FW_VERSION, netIPv4(), text, sizeof(text));
  LittleFS.files.erase(USP_NEWS_FILE);   // as after an update from 0.6.2
  NoticeWalk walk;
  walk.mode().loadNews();
  walk.track(text);
  walk.expect("the news after the start", 1, text);
  world.alert = Alert::Active;
  walk.expect("an alert takes the screen at once", 1, nullptr, Page::Alert);
  walk.expect("no news during the alert", 60, nullptr, Page::Alert);
  world.alert = Alert::Clear;
  walk.expect("the all clear stays for ten minutes", 590, nullptr);
  walk.expect("then the news is back", 15, text);
  walk.expect("the usual screen after it", 21, nullptr);
  walk.expect("the news does not come again", 60, nullptr);
  bool good = walk.mode().newsOpen() && LittleFS.files[USP_NEWS_FILE] == FW_VERSION "+";

  NoticeWalk restarted;
  restarted.mode().loadNews();
  restarted.track(text);
  restarted.expect("not after a restart either", 60, nullptr);
  good = good && restarted.mode().newsOpen() && restarted.mode().closeNews() &&
         !restarted.mode().newsOpen() && LittleFS.files[USP_NEWS_FILE] == FW_VERSION;

  LittleFS.files.erase(USP_NEWS_FILE);
  NoticeWalk read;   // the card is read while the message is on the screen
  read.mode().loadNews();
  read.track(text);
  read.expect("the news once more", 1, text);
  good = good && read.mode().closeNews();
  read.expect("a read card takes the message away", 1, nullptr);
  if (!good) std::fprintf(stderr, "FAIL the news of an update: the card or its file\n");
  return good && walk.passed() && restarted.passed() && read.passed();
}

/** An event of every day with a reminder a day before (src/MiniEvents.h):
 *  the one of tomorrow comes at 9:00 while today's event is not over. */
bool checkReminderOfNextDay() {
  NoticeWalk walk;   // 16.12, 14:25: the reminder of the 17th was at 9:00
  const char* const reminder = "Пт 18.12\nVitamins";
  walk.plan("2026-12-17 --:-- d 1440 Vitamins", reminder);
  walk.expect("nothing before its time", 10, nullptr);
  wait(18 * 3600 + 34 * 60 + 40);   // 17.12, 8:59:50
  walk.expect("nothing until 9:00", 0, nullptr);
  walk.expect("tomorrow's reminder", 20, reminder);
  walk.expect("the usual screen after it", 40, nullptr);
  return walk.passed();
}

/** The reminder of a medicine: it comes again after an alert and every ten
 *  minutes, until the answer. A dose nobody answered is noted once. */
bool checkMedsReminder() {
  world = FakeWorld();
  miniClient = MiniClient();
  hostMillis = kStartMillis;
  Settings s;
  s.setDefaults();
  show(s, kTimePageMask);
  s.clock.miniAlertsOn = true;
  s.clock.miniMeds = "1111111 2026-12-16 00:00 ---------- 14:20,20:00 A|1";
  MiniMode mode;
  mode.clearDoses();
  bool good = true;
  // After `seconds` the reminder must be on the screen, or must not be.
  const auto expect = [&](const char* what, int seconds, bool shown) {
    for (int i = 0; i < seconds; ++i) {
      wait(1);
      mode.service(s);
    }
    mode.service(s);
    const std::vector<uint16_t> drawn = picture();
    // The card of the reminder reaches up to y 8, no other screen has it.
    const bool card = drawn[12 * 240 + 120] == drawn[228 * 240 + 120] &&
                      drawn[12 * 240 + 120] != drawn[3 * 240 + 120];
    if (card == shown) return;
    std::fprintf(stderr, "FAIL medicines, %s\n", what);
    good = false;
  };
  const uint32_t due = kMedsDay + 14 * 60 + 20;
  expect("the reminder", 0, true);
  world.alert = Alert::Active;
  expect("an alert comes first", 2, false);
  world.alert = Alert::Clear;
  expect("it is back after the alert", 11, true);
  expect("its minute is over", 61, false);
  expect("not before ten minutes", 500, false);
  expect("again after ten minutes", 60, true);
  good = good && mode.answerDose(s.clock, due, "A", DoseState::Later) == 200;
  expect("put off", 2, false);
  expect("still put off", 1700, false);
  expect("half an hour later", 110, true);
  LittleFS.writeLimit = 0;
  good = good && mode.answerDose(s.clock, due, "A", DoseState::Taken) == 503;
  expect("an answer that was not saved changes nothing", 1, true);
  LittleFS.writeLimit = SIZE_MAX;
  good = good && mode.answerDose(s.clock, due, "A", DoseState::Taken) == 200 &&
         mode.answerDose(s.clock, due, "A", DoseState::Taken) == 200 &&
         mode.answerDose(s.clock, due, "A", DoseState::Later) == 409 &&
         mode.answerDose(s.clock, due + 60, "A", DoseState::Taken) == 404 &&
         mode.answerDose(s.clock, due, "B", DoseState::Taken) == 404;
  expect("taken", 700, false);
  // Another medicine in the same line of the list has no answer yet.
  const String first = s.clock.miniMeds;
  s.clock.miniMeds = "1111111 2026-12-16 00:00 ---------- 14:20 B|1";
  ++s.clock.miniMedsList;
  expect("another medicine at the same time", 20, true);
  s.clock.miniMeds = first;
  ++s.clock.miniMedsList;
  expect("its minute is over, too", 61, false);
  expect("the first one is still taken", 700, false);
  // 20:00 is never answered: one line in the file, written at midnight.
  for (int i = 0; i < 12 * 60; ++i) {
    wait(60);
    mode.service(s);
  }
  const std::string file = LittleFS.files["/meds.txt"];
  const size_t missed = file.find("\nN ");
  if (missed == std::string::npos || file.find("\nN ", missed + 1) != std::string::npos ||
      file.find("\nT ") == std::string::npos || file.find("\nT ", file.find("\nT ") + 1) != std::string::npos) {
    std::fprintf(stderr, "FAIL medicines, the file:%s", file.c_str());
    good = false;
  }
  return mode.clearDoses() && good;
}

/** A new list of the home server that finds no memory leaves the old one;
 *  an empty one drops it also then. */
bool checkHomeEventsShortOfMemory() {
  const String first = "2026-12-17 10:00 n - A", second = "2026-12-18 10:00 n - B";
  MiniMode mode;
  bool good = mode.setHomeEvents(first) && first == mode.homeEvents();
  String::copiesFail = true;
  good = good && !mode.setHomeEvents(second) && first == mode.homeEvents();
  mode.dropHomeEvents();
  String::copiesFail = false;
  good = good && !*mode.homeEvents();
  return good && mode.setHomeEvents(second) && second == mode.homeEvents();
}

/** Alert checks short of memory: one leaves the list of the home server,
 *  the second in a row drops it. */
bool checkHomeEventsGiveWayToAlerts() {
  world = FakeWorld();
  miniClient = MiniClient();
  hostMillis = kStartMillis;
  Settings s;
  s.setDefaults();
  show(s, kTimePageMask);
  s.clock.miniAlertsOn = true;
  MiniMode mode;
  mode.setHomeEvents("2026-12-17 10:00 n - A");
  const auto keptAfter = [&](uint8_t skips) {
    world.alertSkips = skips;
    mode.invalidate(s);
    mode.service(s);
    return *mode.homeEvents() != 0;
  };
  return keptAfter(0) && keptAfter(1) && !keptAfter(2);
}

/** True when a full repaint changes nothing on the screen of `m`. */
bool repaintsTheSame(MiniMode& m, const Settings& s) {
  const std::vector<uint16_t> drawn = picture();
  m.invalidate(s);
  m.service(s);
  return picture() == drawn;
}

/** An air alert begins and ends over case `c`, with the alert screen first:
 *  the alert takes the whole screen at once and leaves no trace. */
bool alertOverCase(const Case& c) {
  Settings s;
  MiniMode m;
  startCase(c, s, m);
  s.clock.miniAlertsOn = s.clock.miniAlertPriority = true;
  world.alert = Alert::Clear;
  world.regional = RegionalDisplay::Clear;
  m.invalidate(s);
  m.service(s);
  wait(1);
  world.alert = Alert::Active;
  world.regional = RegionalDisplay::ReportedActive;
  world.threats = Missile;
  m.service(s);
  const bool shown = m.page() == Page::Alert && repaintsTheSame(m, s);
  wait(1);
  world.alert = Alert::Clear;
  world.regional = RegionalDisplay::Clear;
  m.service(s);
  const bool gone = m.page() != Page::Alert && repaintsTheSame(m, s);
  if (!shown) std::fprintf(stderr, "FAIL %s: the alert does not take the screen\n", c.name);
  if (!gone) std::fprintf(stderr, "FAIL %s: the alert does not leave the screen\n", c.name);
  return shown && gone;
}

/** True when the outer band of the screen, 4 points wide, has one colour. */
bool edgeIsWhole() {
  constexpr int kEdge = 4, kLast = Arduino_GFX::kWidth - kEdge;
  const std::vector<uint16_t> drawn = picture();
  for (int i = 0; i < int(drawn.size()); ++i) {
    const int x = i % Arduino_GFX::kWidth, y = i / Arduino_GFX::kWidth;
    const bool edge = x < kEdge || y < kEdge || x >= kLast || y >= kLast;
    if (edge && drawn[i] != drawn[0]) return false;
  }
  return true;
}

/** An alert is on over case `c`, shown by the frame only: the frame must be
 *  whole, also when the values of the screen change and are drawn again. */
bool alertFrameStays(const Case& c) {
  Settings s;
  MiniMode m;
  startCase(c, s, m);
  s.clock.miniAlertsOn = s.clock.miniAlertFrame = true;
  s.clock.miniAlertPriority = false;
  world.alert = Alert::Active;
  world.regional = RegionalDisplay::ReportedActive;
  world.threats = Drone;
  m.invalidate(s);
  m.service(s);
  if (m.page() == Page::Alert) return true;   // the test alert: no frame
  const bool first = edgeIsWhole();
  wait(c.step);
  for (int32_t& value : pc.values) value += 500;   // other whole numbers
  m.service(s);
  const bool whole = first && edgeIsWhole() && repaintsTheSame(m, s);
  if (!whole) std::fprintf(stderr, "FAIL %s: the alert frame is not whole\n", c.name);
  return whole;
}

/** The check of alertFrameStays() for every case. */
bool checkAlertFrames() {
  bool passed = true;
  for (const Case& c : kCases) passed = alertFrameStays(c) && passed;
  return passed;
}

/** The screen after a save that changed only the dots taken away. */
std::vector<uint16_t> withDotsOff(MiniMode& m, Settings& s, uint8_t off) {
  s.clock.miniDotsOff = off;
  m.service(s);
  return picture();
}

/** Every choice of dots wipes the dots taken away at once, and putting them
 *  back brings the same picture back. */
bool dotsCanBeTakenAway(const Case& c) {
  Settings s;
  MiniMode m;
  startCase(c, s, m);
  const std::vector<uint16_t> usual = withDotsOff(m, s, 0);
  bool passed = true;
  for (uint8_t off = 1; off <= kAllDots; ++off) {
    // 16 alone takes nothing away: no Shelly is set in these cases.
    const bool changed = withDotsOff(m, s, off) != usual;
    passed = passed && changed == (off != 16) && repaintsTheSame(m, s) &&
             withDotsOff(m, s, 0) == usual;
  }
  return passed;
}

/** The dots of the clock screen and of a screen the owner built. With a
 *  Shelly, taking its dot away leaves the usual four. */
bool checkDotsOff() {
  const Case own = {"", [](Settings& s) { ownScreen(s, "Home|c30"); }};
  Settings s;
  MiniMode m;
  startCase(kCases[0], s, m);
  const std::vector<uint16_t> four = picture();
  voltageScreen(s, ShellyType::Em1, "uk");
  show(s, kTimePageMask | kVoltagePageMask);   // no Shelly is read without its screen
  m.invalidate(s);   // a save on the page: the Shelly is asked from now on
  const bool fifth = withDotsOff(m, s, 0) != four;
  return fifth && withDotsOff(m, s, 16) == four && repaintsTheSame(m, s) &&
         dotsCanBeTakenAway(kCases[0]) && dotsCanBeTakenAway(own);
}

/** The check of alertOverCase() for every case. */
bool checkAlertOverCases() {
  bool passed = true;
  for (const Case& c : kCases) passed = alertOverCase(c) && passed;
  return passed;
}

/** The largest reading that the AIDA64 parser accepts (number() in
 *  MiniAida64Stream.h): 10000009.99 degrees, in hundredths. */
constexpr int32_t kLargestReading = 1000000999;

/** True when `reading` (hundredths of a degree) as the large temperature of
 *  one card changes nothing outside that card, is a dash unless `fits`, and
 *  leaves nothing behind when a usual reading comes next. The card is that
 *  of the CPU, or of the GPU with `gpu`. */
bool largeTemperatureStays(bool gpu, int32_t reading, bool fits) {
  const auto start = [](Settings& s) {
    show(s, kTimePageMask, "en");
    s.aida64.largeTemperature = true;
    pc = {{2300, 6100, 6540, 4100, 4400, 161000, 4200, 0, 6400, 7700}, 0x37f};
  };
  const Case c = {"", start, nullptr, [](MiniMode& m, const Settings&) { m.showPage(Page::Aida64); }, 1};
  Settings s;
  MiniMode m;
  startCase(c, s, m);
  const std::vector<uint16_t> usual = picture();
  const auto drawWith = [&](int32_t value) {
    pc.values[gpu ? kAidaGpuTemp : 1] = value;
    m.service(s);
    return picture();
  };
  const std::vector<uint16_t> odd = drawWith(reading);
  const int left = gpu ? 232 - kAidaCardW : 8;
  bool inside = true;
  for (int i = 0; i < int(odd.size()); ++i) {
    const int x = i % Arduino_GFX::kWidth, y = i / Arduino_GFX::kWidth;
    const bool card = y >= kAidaTop && y < kAidaTop + kAidaCardH &&
                      x >= left && x < left + kAidaCardW;
    if (!card && odd[i] != usual[i]) inside = false;
  }
  // Every reading that does not fit gives the same picture: the dash.
  const bool dash = odd == drawWith(kLargestReading);
  return inside && dash != fits && drawWith(gpu ? 7700 : 6100) == usual;
}

/** The check of largeTemperatureStays() for usual, longest and impossible
 *  readings of both signs. */
bool checkLargeTemperature() {
  for (const bool gpu : {false, true}) {
    for (const int32_t reading : {10400, 99900, -9900})
      if (!largeTemperatureStays(gpu, reading, true)) return false;
    for (const int32_t reading : {100000, -100000, -kLargestReading})
      if (!largeTemperatureStays(gpu, reading, false)) return false;
  }
  return true;
}

/** The scenes of the live panel: the cases of the panel screens. */
const char* sceneName(size_t index) {
  return index < sizeof(kCases) / sizeof(kCases[0]) ? kCases[index].name : nullptr;
}
bool startScene(const char* name, Settings& s, MiniMode& m) {
  for (const Case& c : kCases) {
    if (std::strcmp(name, c.name)) continue;
    m = MiniMode();   // only now: an unknown name must change nothing
    startCase(c, s, m);
    return true;
  }
  return false;
}

/** Draws the next update of `m` and is true when no point of it blinked and
 *  nothing old was left on the screen. */
bool updatesSmoothly(const char* what, MiniMode& m, const Settings& s) {
  gfxDev()->watch();
  m.service(s);
  const int blinked = gfxDev()->blinked();
  if (!blinked && repaintsTheSame(m, s)) return true;
  std::fprintf(stderr, "FAIL smooth update, %s: %d points blinked\n", what, blinked);
  return false;
}

/** The parts that change every second do not blink: five seconds of the case
 *  `name` with ten updates a second, as on the panel. */
bool secondsAreSmooth(const char* name) {
  Settings s;
  MiniMode m;
  if (!startScene(name, s, m)) return false;
  const std::vector<uint16_t> first = picture();
  for (int step = 1; step <= 50; ++step) {
    hostMillis += 100;
    if (step % 10 == 0) ++world.now;
    if (!updatesSmoothly(name, m, s)) return false;
  }
  return picture() != first;
}

/** New readings on the PC screen of the case `name` do not blink while the
 *  large numbers keep their length. */
bool readingsAreSmooth(const char* name) {
  Settings s;
  MiniMode m;
  if (!startScene(name, s, m)) return false;
  for (int i = 0; i < 10; ++i) {
    const std::vector<uint16_t> before = picture();
    // Whole percents, degrees and watts, and network rates of any length.
    for (const int index : {0, 1, 2, 3, 4, 8, 9}) pc.values[index] += i % 2 ? -100 : 100;
    pc.values[5] = i % 3 * 98765;
    pc.values[6] += 12345;
    if (!updatesSmoothly(name, m, s) || picture() == before) return false;
  }
  return true;
}

/** Numbers that get longer or shorter, and sensors that come and go, leave
 *  nothing old on the PC screen. */
bool oddReadingsLeaveNothing(const char* name) {
  Settings s;
  MiniMode m;
  if (!startScene(name, s, m)) return false;
  const Aida64Sample usual = pc;
  for (const int32_t reading : {0, 900, 10000, -500, -1500, 150000, kLargestReading}) {
    for (int index = 0; index < 10; ++index) {
      if (index == int(kAidaFps)) continue;
      pc = usual;
      pc.values[index] = reading;
      m.service(s);
      bool same = repaintsTheSame(m, s);
      pc.valid &= ~(1u << index);
      m.service(s);
      same = repaintsTheSame(m, s) && same;
      if (same) continue;
      std::fprintf(stderr, "FAIL %s: reading %d leaves old points\n", name, index);
      return false;
    }
  }
  return true;
}

/** Updates that come every second or two do not blink (issue 505). */
bool checkSmoothUpdates() {
  bool passed = true;
  for (const char* name : {"clock-uk", "alert-kyiv-ballistic-uk", "alert-footer-on-clock",
                           "alert-frame-on-weather", "clock-flip-seconds-second-city-ru",
                           "timer-uk", "voltage-3-phases-uk", "voltage-no-answer-ru"})
    passed = secondsAreSmooth(name) && passed;
  for (const char* name : {"aida64-live", "aida64-gpu", "aida64-large-temperature"})
    passed = readingsAreSmooth(name) && oddReadingsLeaveNothing(name) && passed;
  return passed && oddReadingsLeaveNothing("aida64-gpu-fps-uk");
}

#if USP_ROUND_SCREEN
/** True when the corners beside the round glass have only the background:
 *  a text that is too long would stand there, cut by the edge. */
bool insideCircle(const char* name) {
  constexpr int kSize = Arduino_GFX::kWidth, kFar = kSize / 2 + 3;
  const std::vector<uint16_t> all = picture();
  for (int i = 0; i < int(all.size()); ++i) {
    const int x = i % kSize - kSize / 2, y = i / kSize - kSize / 2;
    if (x * x + y * y <= kFar * kFar || all[i] == all[0]) continue;
    std::printf("FAIL %s: a point outside the circle at x=%d y=%d\n", name, i % kSize, i / kSize);
    return false;
  }
  return true;
}

/** Too little external memory, at the first or at the second block: the
 *  usual screen stays and no block is kept. The memory is asked for again
 *  only after a minute, and then the round screen comes. Runs before any
 *  other drawing: the panel keeps its picture for good. */
bool checkRoundMemory() {
  for (const int failing : {1, 2}) {
    FrameCanvas canvas;
    hostHeap = HostHeap();
    hostHeap.failAt = failing;
    bool good = !canvas.begin() && !hostHeap.blocks && hostHeap.calls == failing;
    hostMillis += FrameCanvas::kRetryMs - 1;
    good = good && !canvas.begin() && hostHeap.calls == failing;
    hostMillis += 1;
    good = good && canvas.begin() && canvas.begin() && hostHeap.blocks == 2;
    if (good && hostHeap.calls == failing + 2) continue;
    std::printf("FAIL no memory for block %d of the round picture\n", failing);
    return false;
  }
  hostHeap = HostHeap();
  hostHeap.failAt = 2;
  hostMillis = kStartMillis;
  Settings s;
  s.setDefaults();
  kCases[0].setup(s);
  MiniMode first;
  first.service(s);
  const std::vector<uint16_t> usual = picture();   // without memory
  MiniMode m;
  startCase(kCases[0], s, m);   // drawn twice, 61 seconds apart
  const bool back = hostHeap.calls == 4 && hostHeap.blocks == 2;
  const std::vector<uint16_t> round = picture();
  // The ring at the very top is only on the round screen.
  const int top = 3 * Arduino_GFX::kWidth + Arduino_GFX::kWidth / 2;
  const bool fellBack = usual[top] == usual[0] && round[top] != round[0];
  hostHeap = HostHeap();
  hostHeap.failAt = 2;
  if (back && fellBack && repaintsTheSame(m, s) && picture() == round && !hostHeap.calls) return true;
  std::printf("FAIL the round screen does not come when there is memory again\n");
  return false;
}

#else
bool insideCircle(const char*) { return true; }   // a square glass
#endif

#if USP_SQUARE_SCREEN
#include "square_checks.h"
#endif

#if USP_STRIP_SCREEN
/** True when a column from `left` to `right` has a point that differs. */
bool columnsDiffer(const std::vector<uint16_t>& a, const std::vector<uint16_t>& b, int left, int right) {
  for (int i = 0; i < int(a.size()); ++i) {
    const int x = i % Arduino_GFX::kWidth;
    if (x >= left && x < right && a[i] != b[i]) return true;
  }
  return false;
}

/** The long glass: a start-up screen stands alone in the middle, and the
 *  time beside a screen of 240 x 240 points goes on. Runs before the cases:
 *  the panel has no data yet. */
bool checkBeside() {
  const std::vector<uint16_t> black(Arduino_GFX::kWidth * Arduino_GFX::kHeight, 0);
  gfxBoot("USP Mini", "test");
  const bool alone = !columnsDiffer(picture(), black, 0, 234) && columnsDiffer(picture(), black, 234, 406) &&
                     !columnsDiffer(picture(), black, 406, 640);
  Settings s;
  MiniMode m;
  if (!startScene("map-signs-uk", s, m)) return false;
  const std::vector<uint16_t> before = picture();
  hostMillis += 60000;
  world.now += 60;
  m.service(s);
  const bool goesOn = columnsDiffer(picture(), before, 206, 440);
  if (alone && goesOn) return true;
  std::printf("FAIL beside the small screen: alone %d, the time goes on %d\n", alone, goesOn);
  return false;
}
#endif

#if USP_FRAME_CANVAS
/** Every case on a larger glass, also the screens made for 240 x 240, and
 *  an alert that begins and ends over each of them. */
int checkLargeGlass(const char* folder) {
#if USP_ROUND_SCREEN
  if (!checkRoundMemory()) return 1;   // it has named what is wrong
#endif
#if USP_STRIP_SCREEN
  if (!checkBeside()) return 1;   // the same
#endif
  int drawn = 0, failed = 0;
  for (const Case& c : kCases) {
    ++drawn;
    failed += !(drawCase(c, folder) && stayedInside(c.name) && insideCircle(c.name));
  }
  if (!checkAlertOverCases()) ++failed;   // it has named the case
#if USP_SQUARE_SCREEN
  if (!checkWindows(folder)) ++failed;    // it has named what is wrong
#endif
  std::printf("%d cases drawn, %d failed\n", drawn, failed);
  return failed ? 1 : 0;
}
#endif

/** True when `name` is one of the names asked for (all when none is asked). */
bool wanted(const char* name, int count, char** names) {
  for (int i = 0; i < count; ++i)
    if (!std::strcmp(names[i], name)) return true;
  return count == 0;
}

/** The first of `names` that no case has, or nullptr when all are known. */
const char* unknownName(int count, char** names) {
  for (int i = 0; i < count; ++i) {
    bool found = false;
    for (const Case& c : kCases) found = found || !std::strcmp(names[i], c.name);
    for (const StatusCase& c : kStatusCases) found = found || !std::strcmp(names[i], c.name);
    if (!found) return names[i];
  }
  return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s <folder> [case ...] | --live\n", argv[0]);
    return 2;
  }
  if (!std::strcmp(argv[1], "--live")) {
    Settings start;
    start.setDefaults();
    gfxBegin(start);
    return livePanel({sceneName, startScene});
  }
  const char* folder = argv[1];
  const int count = argc - 2;   // the case names asked for
  char** names = argv + 2;
  if (const char* name = unknownName(count, names)) {
    std::fprintf(stderr, "no case is called %s\n", name);
    return 2;
  }
  Settings start;
  start.setDefaults();
  gfxBegin(start);   // the panel starts as in the firmware
#if USP_FRAME_CANVAS
  return checkLargeGlass(folder);
#endif
  if (!checkFeedSettings()) {
    std::fprintf(stderr, "FAIL feed configuration or polling after settings change\n");
    return 1;
  }
  if (!checkFlipTurn() || !checkWeatherMotion()) return 1;   // they have named what is wrong
  int drawn = 0, failed = 0;
  for (const Case& c : kCases) {
    if (!wanted(c.name, count, names)) continue;
    ++drawn;
    failed += !(drawCase(c, folder) && stayedInside(c.name));
  }
  for (const StatusCase& c : kStatusCases) {
    if (!wanted(c.name, count, names)) continue;
    ++drawn;
    failed += !(drawStatusCase(c, folder) && stayedInside(c.name));
  }
  if (!checkSignsComeBack()) {
    std::fprintf(stderr, "FAIL threat signs that got old and came again\n");
    return 1;
  }
  if (!checkPlaceBesideDot()) return 1;   // it has named the place
  if (!checkReminders()) {
    std::fprintf(stderr, "FAIL a reminder due during an alert\n");
    return 1;
  }
  if (!checkClockWrites()) {
    std::fprintf(stderr, "FAIL clock writes or incremental clock pixels\n");
    return 1;
  }
  if (!checkEvents() || !checkEventSwitchedOff()) return 1;   // they have named the moment
  if (!checkOwnScreensWithTimer()) {
    std::fprintf(stderr, "FAIL own screens together with the timer\n");
    return 1;
  }
  if (!checkTimerOrder()) {
    std::fprintf(stderr, "FAIL what the timer gives way to\n");
    return 1;
  }
  if (!checkSmoothUpdates()) return 1;   // it has named the screen
  if (!checkDotsOff()) {
    std::fprintf(stderr, "FAIL taking status dots away\n");
    return 1;
  }
  if (!checkNewYear()) return 1;   // it has named the moment
  if (!checkLargeTemperature()) {
    std::fprintf(stderr, "FAIL a large temperature leaves its card\n");
    return 1;
  }
  if (!checkRotationAfterFireworks()) {
    std::fprintf(stderr, "FAIL rotation after the New Year fireworks\n");
    return 1;
  }
  if (!checkNotices()) return 1;   // it has named the message
  if (!checkReminderAmongNotices() || !checkReminderOfNextDay()) return 1;
  if (!checkNews()) return 1;
  if (!checkMedsReminder()) return 1;   // it has named the step
  if (!checkHomeEventsGiveWayToAlerts()) {
    std::fprintf(stderr, "FAIL the events of a home server and the memory of alert checks\n");
    return 1;
  }
  if (!checkHomeEventsShortOfMemory()) {
    std::fprintf(stderr, "FAIL a new list of events without memory for it\n");
    return 1;
  }
  if (!count && !checkAlertOverCases()) return 1;   // it has named the case
  if (!count && !checkAlertFrames()) return 1;      // it has named the case
  std::printf("%d cases drawn, %d failed\n", drawn, failed);
  return drawn && !failed ? 0 : 1;
}
