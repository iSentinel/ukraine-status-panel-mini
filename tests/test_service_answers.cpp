// Host test of how the panel reads the answers of the weather service
// (Open-Meteo) and of the Kyiv alert service (Kyiv Digital): parseWeather()
// and parseAlert() in src/MiniData.h, with the weather codes
// (src/MiniWeatherCodes.h) and the alert causes (src/MiniThreat.h).
//
// The answers are files in tests/samples (its README.md says where each
// comes from). The test reads a whole answer as the panel does, then
// spoils one thing at a time and expects the panel to refuse the answer
// and to keep what it showed before.
//
// Raw text that is cut off or is no JSON is tried as well, through the
// same JSON step the panel uses before these readers.
//
// The regional alert list (NEPTUN) has its own tests
// (tests/test_regional_*.cpp); the wind and the ice warning are in
// tests/test_weather_extra.cpp.
//
// Build and run from the project folder (tools/run_host_tests.py does the same):
//   g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_service_answers.cpp -o /tmp/t && /tmp/t
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include <ArduinoJson.h>
#include "MiniData.h"

using namespace uspmini;

namespace {

int failed = 0;

// Count a failed check and say which one it was.
void expect(const char* what, bool ok) {
  if (ok) return;
  ++failed;
  std::printf("FAIL: %s\n", what);
}

// Read the answer tests/samples/<name> into `doc`.
void load(const char* name, JsonDocument& doc) {
  std::ifstream file(std::string("tests/samples/") + name);
  std::stringstream text;
  text << file.rdbuf();
  const bool ok = file.good() && !deserializeJson(doc, text.str());
  expect(name, ok);
}

// True when two temperatures are the same to a hundredth of a degree.
bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

// One way to spoil an answer.
struct Spoil {
  const char* what;
  void (*apply)(JsonDocument&);
};

// A weather the panel showed before the answer came: every field is set
// and differs from the sample answers.
Weather shownBefore() {
  Weather w;
  w.temp = 11;
  w.feels = 9;
  w.humidity = 40;
  w.wind = 7;
  w.code = 45;
  w.forecastDays = 2;
  for (int i = 0; i < kForecastDaysMax; i++) {
    w.days[i].high = float(20 + i);
    w.days[i].low = float(10 + i);
    w.days[i].code = uint8_t(80 + i);
    std::snprintf(w.days[i].date, sizeof w.days[i].date, "0%d.07", i + 1);
  }
  return w;
}

// True when every field of two weathers is the same.
bool sameWeather(const Weather& a, const Weather& b) {
  bool same = a.temp == b.temp && a.feels == b.feels && a.humidity == b.humidity &&
              a.wind == b.wind && a.code == b.code && a.forecastDays == b.forecastDays;
  for (int i = 0; i < kForecastDaysMax; i++) {
    same = same && a.days[i].high == b.days[i].high && a.days[i].low == b.days[i].low &&
           a.days[i].code == b.days[i].code && !strcmp(a.days[i].date, b.days[i].date);
  }
  return same;
}

// The answer `doc` must be refused for `days` forecast days, and the
// weather shown before must stay as it was, field by field.
void weatherRefused(const char* what, const JsonDocument& doc, int days) {
  Weather w = shownBefore();
  expect(what, !parseWeather(doc.as<JsonVariantConst>(), w, days));
  expect(what, sameWeather(w, shownBefore()));
}

// A whole answer with a forecast: every number reaches the screen data.
void forecastAnswer() {
  JsonDocument doc;
  load("open_meteo_forecast.json", doc);
  Weather w = shownBefore();
  expect("the forecast answer is taken", parseWeather(doc.as<JsonVariantConst>(), w, 3));
  expect("weather now", near(w.temp, -3.4f) && near(w.feels, -8.1f) && near(w.humidity, 86) &&
                            near(w.wind, 3.61f) && w.code == 71);
  expect("three days", w.forecastDays == 3);
  const char* const dates[] = {"17.12", "18.12", "19.12"};
  const float highs[] = {-1.2f, 0.4f, 2.5f}, lows[] = {-6.8f, -4.0f, -0.5f};
  const uint8_t codes[] = {71, 3, 61};
  for (int i = 0; i < 3; i++) {
    const Day& day = w.days[i];
    expect(dates[i], !strcmp(day.date, dates[i]) && near(day.high, highs[i]) &&
                         near(day.low, lows[i]) && day.code == codes[i]);
  }
  Weather now = shownBefore();
  expect("the same answer without the forecast asked",
         parseWeather(doc.as<JsonVariantConst>(), now, 0) && now.forecastDays == 0 &&
             near(now.temp, -3.4f));
  // The panel asks for as many days as it shows: other counts are refused.
  weatherRefused("three days in the answer, two asked", doc, 2);
  weatherRefused("three days in the answer, one asked", doc, 1);
  weatherRefused("four days asked", doc, 4);
}

// Five days: the sample answer with two more days.
void fiveDayAnswer() {
  JsonDocument doc;
  load("open_meteo_forecast.json", doc);
  JsonObject daily = doc["daily"];
  for (const char* date : {"2026-12-20", "2026-12-21"}) {
    daily["time"].add(date);
    daily["weather_code"].add(73);
    daily["temperature_2m_max"].add(-11.6);
    daily["temperature_2m_min"].add(-19.7);
  }
  Weather w = shownBefore();
  expect("five days are taken", parseWeather(doc.as<JsonVariantConst>(), w, 5) &&
                                    w.forecastDays == 5);
  const Day& last = w.days[4];
  expect("the fifth day", !strcmp(last.date, "21.12") && near(last.high, -11.6f) &&
                              near(last.low, -19.7f) && last.code == 73);
  expect("the third day is still there", !strcmp(w.days[2].date, "19.12"));
  weatherRefused("five days in the answer, three asked", doc, 3);
  weatherRefused("six days asked", doc, 6);
  daily["temperature_2m_min"][4] = nullptr;
  weatherRefused("the fifth day has no low", doc, 5);
  daily["temperature_2m_min"].remove(4);
  weatherRefused("four lows for five days", doc, 5);
}

// An answer without forecast days, for a place abroad.
void nowAnswer() {
  JsonDocument doc;
  load("open_meteo_now.json", doc);
  Weather w = shownBefore();
  expect("the answer without days is taken", parseWeather(doc.as<JsonVariantConst>(), w, 0));
  expect("weather now abroad", near(w.temp, 4.0f) && near(w.feels, 0.3f) &&
                                   near(w.humidity, 52) && w.code == 2 && w.forecastDays == 0);
  weatherRefused("days asked, none in the answer", doc, 3);

  JsonDocument limit;
  load("open_meteo_limit.json", limit);
  weatherRefused("the service refuses: too many requests", limit, 0);
  JsonDocument other;
  for (const char* text : {"{}", "[]", "null", "\"ok\"", "{\"current\":5}", "{\"current\":[]}"}) {
    deserializeJson(other, text);
    weatherRefused(text, other, 0);
  }
}

// Things that make the weather now unusable.
const Spoil kSpoilNow[] = {
    {"no temperature", [](JsonDocument& d) { d["current"].remove("temperature_2m"); }},
    {"temperature as text", [](JsonDocument& d) { d["current"]["temperature_2m"] = "-3.4"; }},
    {"temperature null", [](JsonDocument& d) { d["current"]["temperature_2m"] = nullptr; }},
    {"temperature below -90", [](JsonDocument& d) { d["current"]["temperature_2m"] = -90.5; }},
    {"temperature above 70", [](JsonDocument& d) { d["current"]["temperature_2m"] = 70.5; }},
    {"no felt temperature", [](JsonDocument& d) { d["current"].remove("apparent_temperature"); }},
    {"felt temperature above 90", [](JsonDocument& d) { d["current"]["apparent_temperature"] = 91; }},
    {"no humidity", [](JsonDocument& d) { d["current"].remove("relative_humidity_2m"); }},
    {"humidity above 100", [](JsonDocument& d) { d["current"]["relative_humidity_2m"] = 101; }},
    {"humidity below 0", [](JsonDocument& d) { d["current"]["relative_humidity_2m"] = -1; }},
    {"no weather code", [](JsonDocument& d) { d["current"].remove("weather_code"); }},
    {"weather code 100", [](JsonDocument& d) { d["current"]["weather_code"] = 100; }},
    {"weather code below 0", [](JsonDocument& d) { d["current"]["weather_code"] = -1; }},
    {"weather code with a fraction", [](JsonDocument& d) { d["current"]["weather_code"] = 3.5; }},
    {"weather code as text", [](JsonDocument& d) { d["current"]["weather_code"] = "71"; }},
    {"no weather now at all", [](JsonDocument& d) { d.remove("current"); }},
};

// Things that make the forecast days unusable.
const Spoil kSpoilDays[] = {
    {"no days at all", [](JsonDocument& d) { d.remove("daily"); }},
    {"no dates", [](JsonDocument& d) { d["daily"].remove("time"); }},
    {"two dates for three days", [](JsonDocument& d) { d["daily"]["time"].remove(2); }},
    {"four highs for three days", [](JsonDocument& d) { d["daily"]["temperature_2m_max"].add(1.0); }},
    {"no lows", [](JsonDocument& d) { d["daily"].remove("temperature_2m_min"); }},
    {"two codes for three days", [](JsonDocument& d) { d["daily"]["weather_code"].remove(0); }},
    {"a low above its high", [](JsonDocument& d) { d["daily"]["temperature_2m_min"][1] = 0.5; }},
    {"a high that is null", [](JsonDocument& d) { d["daily"]["temperature_2m_max"][2] = nullptr; }},
    {"a high above 70", [](JsonDocument& d) { d["daily"]["temperature_2m_max"][0] = 71; }},
    {"a day code of 100", [](JsonDocument& d) { d["daily"]["weather_code"][1] = 100; }},
    {"a date that is a number", [](JsonDocument& d) { d["daily"]["time"][0] = 20261217; }},
    {"a date with the time", [](JsonDocument& d) { d["daily"]["time"][0] = "2026-12-17T00:00"; }},
    {"30 February", [](JsonDocument& d) { d["daily"]["time"][0] = "2026-02-30"; }},
    {"29 February of a usual year", [](JsonDocument& d) { d["daily"]["time"][0] = "2027-02-29"; }},
    {"29 February 2100", [](JsonDocument& d) { d["daily"]["time"][0] = "2100-02-29"; }},
    {"month 13", [](JsonDocument& d) { d["daily"]["time"][0] = "2026-13-01"; }},
    {"day 0", [](JsonDocument& d) { d["daily"]["time"][0] = "2026-12-00"; }},
    {"a date with dots", [](JsonDocument& d) { d["daily"]["time"][0] = "2026.12.17"; }},
    {"a date with a letter", [](JsonDocument& d) { d["daily"]["time"][0] = "2026-12-1a"; }},
};

// Each spoiled answer is refused and changes nothing on the screen.
void spoiledWeather() {
  for (const Spoil& spoil : kSpoilNow) {
    JsonDocument doc;
    load("open_meteo_forecast.json", doc);
    spoil.apply(doc);
    weatherRefused(spoil.what, doc, 0);
    weatherRefused(spoil.what, doc, 3);
  }
  for (const Spoil& spoil : kSpoilDays) {
    JsonDocument doc;
    load("open_meteo_forecast.json", doc);
    spoil.apply(doc);
    weatherRefused(spoil.what, doc, 3);
    Weather w;
    expect("without days asked the days do not matter",
           parseWeather(doc.as<JsonVariantConst>(), w, 0));
  }
}

// Values at the very ends of the ranges are real weather and are taken.
void weatherEnds() {
  JsonDocument doc;
  load("open_meteo_forecast.json", doc);
  doc["current"]["temperature_2m"] = -90;
  doc["current"]["apparent_temperature"] = -100;
  doc["current"]["relative_humidity_2m"] = 0;
  doc["current"]["weather_code"] = 99;
  doc["daily"]["time"][0] = "2028-02-29";            // a leap year
  doc["daily"]["temperature_2m_max"][0] = 70;
  doc["daily"]["temperature_2m_min"][0] = 70;         // low equal to high
  doc["daily"]["weather_code"][0] = 0;
  Weather w;
  expect("the ends of the ranges are taken", parseWeather(doc.as<JsonVariantConst>(), w, 3));
  expect("their values", w.temp == -90 && w.feels == -100 && w.humidity == 0 && w.code == 99 &&
                             !strcmp(w.days[0].date, "29.02") && w.days[0].low == 70);
  // Whole numbers where the service usually sends fractions.
  doc["current"]["temperature_2m"] = 5;
  doc["current"]["relative_humidity_2m"] = 100;
  expect("whole numbers are taken",
         parseWeather(doc.as<JsonVariantConst>(), w, 3) && w.temp == 5 && w.humidity == 100);
}

// The kind of weather for every code the service can send (WMO codes).
void weatherKinds() {
  struct Kind { Condition kind; int codes[8]; };   // lists end with -1
  const Kind kinds[] = {
      {Condition::Clear, {0, -1}},
      {Condition::Cloud, {1, 2, 3, -1}},
      {Condition::Fog, {45, 48, -1}},
      {Condition::Drizzle, {51, 53, 55, 56, 57, -1}},
      {Condition::Rain, {61, 63, 65, 66, 67, -1}},
      {Condition::Rain, {80, 81, 82, -1}},
      {Condition::Snow, {71, 73, 75, 77, 85, 86, -1}},
      {Condition::Storm, {95, 96, 99, -1}},
  };
  bool known[100] = {};
  for (const Kind& kind : kinds) {
    for (const int* code = kind.codes; *code >= 0; ++code) {
      known[*code] = true;
      char what[32];
      std::snprintf(what, sizeof what, "weather code %d", *code);
      expect(what, condition(uint8_t(*code)) == kind.kind);
    }
  }
  for (int code = 0; code < 100; code++) {
    if (!known[code])
      expect("a code the service does not use is unknown weather",
             condition(uint8_t(code)) == Condition::Unknown);
  }
}

// The answer `doc` of the alert service must be refused, and the alert
// state shown before must stay. Both states are tried: a refused answer
// neither clears an alert (with drones) nor raises one while it is quiet.
void alertRefused(const char* what, const JsonDocument& doc) {
  bool active = true;
  uint8_t threats = Drone;
  expect(what, !parseAlert(doc.as<JsonVariantConst>(), active, threats));
  expect(what, active && threats == Drone);
  active = false;
  threats = 0;
  expect(what, !parseAlert(doc.as<JsonVariantConst>(), active, threats));
  expect(what, !active && threats == 0);
}

// Whole answers of the Kyiv alert service.
void alertAnswers() {
  JsonDocument doc;
  load("kyiv_alert_quiet.json", doc);
  bool active = true;
  uint8_t threats = Drone;
  expect("the quiet answer is taken", parseAlert(doc.as<JsonVariantConst>(), active, threats));
  expect("no alert, no causes", !active && threats == 0);

  load("kyiv_alert_active.json", doc);
  expect("the alert answer is taken", parseAlert(doc.as<JsonVariantConst>(), active, threats));
  expect("alert with drones and ballistic missiles", active && threats == (Drone | Ballistic));
  expect("ballistic missiles give the colour", threatColor(threats) == ThreatColor::Ballistic);

  doc["current"]["causes"].to<JsonArray>();
  expect("an alert without causes is still an alert",
         parseAlert(doc.as<JsonVariantConst>(), active, threats) && active && threats == 0);
  doc["current"]["causes"].add("something-new");
  expect("an unknown cause is still an alert",
         parseAlert(doc.as<JsonVariantConst>(), active, threats) && active && threats == Other);
}

// Things that make an alert answer unusable.
const Spoil kSpoilAlert[] = {
    {"no current state", [](JsonDocument& d) { d.remove("current"); }},
    {"current state is a list", [](JsonDocument& d) { d["current"].to<JsonArray>(); }},
    {"no state", [](JsonDocument& d) { d["current"].remove("state"); }},
    {"state 2", [](JsonDocument& d) { d["current"]["state"] = 2; }},
    {"state -1", [](JsonDocument& d) { d["current"]["state"] = -1; }},
    {"state as text", [](JsonDocument& d) { d["current"]["state"] = "1"; }},
    {"state as true", [](JsonDocument& d) { d["current"]["state"] = true; }},
    {"state null", [](JsonDocument& d) { d["current"]["state"] = nullptr; }},
    {"no causes", [](JsonDocument& d) { d["current"].remove("causes"); }},
    {"causes as text", [](JsonDocument& d) { d["current"]["causes"] = "drone"; }},
    {"a cause that is a number", [](JsonDocument& d) { d["current"]["causes"].add(5); }},
    {"a cause that is null", [](JsonDocument& d) { d["current"]["causes"].add(nullptr); }},
    {"no time of the state", [](JsonDocument& d) { d["current"].remove("created_at"); }},
    {"time of the state as a number", [](JsonDocument& d) { d["current"]["created_at"] = 1797480837; }},
};

// Each spoiled alert answer is refused: the panel never clears or raises
// an alert from an answer it does not understand.
void spoiledAlert() {
  for (const char* file : {"kyiv_alert_quiet.json", "kyiv_alert_active.json"}) {
    for (const Spoil& spoil : kSpoilAlert) {
      JsonDocument doc;
      load(file, doc);
      spoil.apply(doc);
      alertRefused(spoil.what, doc);
    }
  }
  JsonDocument doc;
  load("kyiv_alert_quiet.json", doc);
  doc["current"]["causes"].add("drone");
  alertRefused("\"no alert\" with a cause contradicts itself", doc);
  for (const char* text : {"{}", "[]", "null", "{\"state\":1,\"causes\":[],\"created_at\":\"x\"}"}) {
    deserializeJson(doc, text);
    alertRefused(text, doc);
  }
}

// The causes of an alert and which of them gives the screen its colour.
void alertCauses() {
  struct Cause { const char* name; uint8_t bits; };
  const Cause causes[] = {{"drone", Drone}, {"massive-drone", Drone}, {"missile", Missile},
                          {"missile-drone", Missile | Drone}, {"ballistic", Ballistic},
                          {"mig", Mig}, {"", Other}, {"Drone", Other}, {"artillery", Other}};
  for (const Cause& cause : causes) expect(cause.name, threatBits(cause.name) == cause.bits);
  expect("no cause text at all", threatBits(nullptr) == Other);

  // The most dangerous cause wins: ballistic, missile, general, drones.
  expect("drones only", threatColor(Drone) == ThreatColor::Drones);
  expect("drones and missiles", threatColor(Drone | Missile) == ThreatColor::Missiles);
  expect("everything at once",
         threatColor(Drone | Missile | Ballistic | Mig | Bomb | Other) == ThreatColor::Ballistic);
  for (uint8_t general : {uint8_t(Mig), uint8_t(Bomb), uint8_t(Other)}) {
    expect("a general cause next to drones", threatColor(general | Drone) == ThreatColor::General);
    expect("a missile next to a general cause", threatColor(general | Missile) == ThreatColor::Missiles);
  }
  expect("no cause", threatColor(0) == ThreatColor::General);
  expect("names for the status page",
         !strcmp(threatName(Drone), "drone") && !strcmp(threatName(Missile | Drone), "missile") &&
             !strcmp(threatName(Ballistic), "ballistic") && !strcmp(threatName(0), "unspecified"));
}

// Give the raw text of an answer to the readers as the panel does
// (fetch() in src/MiniClient.cpp): the text must first be whole JSON, then
// the weather reader (for 0 and 3 days) and the alert reader get it.
// True when any of them takes it.
bool rawTaken(const char* text, size_t size) {
  JsonDocument doc;
  if (deserializeJson(doc, text, size)) return false;
  Weather w;
  bool active = false;
  uint8_t threats = 0;
  return parseWeather(doc.as<JsonVariantConst>(), w, 0) ||
         parseWeather(doc.as<JsonVariantConst>(), w, 3) ||
         parseAlert(doc.as<JsonVariantConst>(), active, threats);
}

// The whole text of tests/samples/<name>, without the line end.
std::string sampleText(const char* name) {
  std::ifstream file(std::string("tests/samples/") + name);
  std::stringstream text;
  text << file.rdbuf();
  std::string out = text.str();
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
  return out;
}

// An answer cut off anywhere, and text that is no JSON, is never taken.
void brokenText() {
  for (const char* name : {"open_meteo_forecast.json", "open_meteo_now.json",
                           "kyiv_alert_quiet.json", "kyiv_alert_active.json"}) {
    const std::string whole = sampleText(name);
    expect(name, rawTaken(whole.data(), whole.size()));
    size_t taken = 0;
    for (size_t cut = 0; cut < whole.size(); cut++) taken += rawTaken(whole.data(), cut);
    expect("an answer cut off at any place is refused", taken == 0);
  }
  const char* const texts[] = {
      "", " ", "{", "}", "\"current\"", "<html><body>502 Bad Gateway</body></html>",
      // The alert service gives XML when a client asks for it.
      "<root><current><state>1</state><causes/><created_at>2026-12-17 04:13:57</created_at></current></root>",
      "{\"current\":{\"state\":1,\"causes\":[\"drone\",],\"created_at\":\"x\"}}",
      "{'current':{'state':1,'causes':[],'created_at':'x'}"};
  for (const char* text : texts) expect(text, !rawTaken(text, strlen(text)));
  // Kept as it is today, not as a promise: the JSON step stops after the
  // first whole value, so text after a whole answer is not looked at.
  const char* const tail =
      "{\"current\":{\"state\":1,\"causes\":[],\"created_at\":\"2026-12-17 04:13:57\"}} extra";
  expect("text after a whole answer is ignored", rawTaken(tail, strlen(tail)));
}

}  // namespace

int main() {
  forecastAnswer();
  fiveDayAnswer();
  nowAnswer();
  spoiledWeather();
  weatherEnds();
  weatherKinds();
  alertAnswers();
  spoiledAlert();
  alertCauses();
  brokenText();
  if (failed) {
    std::printf("%d check(s) failed\n", failed);
    return 1;
  }
  std::printf("service answers: all checks passed\n");
  return 0;
}
