// Wind and the ice warning of the weather screen.
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_weather_extra.cpp
#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>
#include "MiniData.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// An answer in the shape Open-Meteo gives for the "current" block.
static bool parse(const char* current, Weather& out) {
  JsonDocument doc;
  char body[256];
  std::snprintf(body, sizeof body, "{\"current\":{%s}}", current);
  if (deserializeJson(doc, body)) return false;
  return parseWeather(doc.as<JsonVariantConst>(), out);
}

static void testParse() {
  Weather w;
  check("the wind is read",
        parse("\"temperature_2m\":0.4,\"apparent_temperature\":-3.1,"
              "\"relative_humidity_2m\":91,\"weather_code\":61,"
              "\"wind_speed_10m\":5.2", w) &&
        w.wind > 5.1f && w.wind < 5.3f);
  check("weather without wind is still accepted",
        parse("\"temperature_2m\":10,\"apparent_temperature\":9,"
              "\"relative_humidity_2m\":50,\"weather_code\":1", w) &&
        w.wind < 0);
  check("a wind that cannot be real is not shown",
        parse("\"temperature_2m\":10,\"apparent_temperature\":9,"
              "\"relative_humidity_2m\":50,\"weather_code\":1,"
              "\"wind_speed_10m\":900", w) && w.wind < 0);
}

// Failed refreshes must not overwrite the last valid observation.
static void testCachePreservation() {
  Weather w;
  check("initial cached weather accepted",
        parse("\"temperature_2m\":17,\"apparent_temperature\":15,"
              "\"relative_humidity_2m\":64,\"weather_code\":3,"
              "\"wind_speed_10m\":4", w));
  check("invalid humidity rejected",
        !parse("\"temperature_2m\":25,\"apparent_temperature\":24,"
               "\"relative_humidity_2m\":101,\"weather_code\":0", w));
  check("last good weather preserved",
        w.temp == 17 && w.code == 3 && w.wind == 4);
}

static Weather weather(float temp, uint8_t code) {
  Weather w;
  w.temp = temp;
  w.code = code;
  return w;
}

static void testIce() {
  check("rain at 0 degrees: ice", iceRisk(weather(0, 61)));
  check("drizzle at -2 degrees: ice", iceRisk(weather(-2, 53)));
  check("freezing rain at any temperature: ice", iceRisk(weather(3, 66)));
  check("cloudy at 0 degrees: no ice", !iceRisk(weather(0, 3)));
  check("rain at +5 degrees: no ice", !iceRisk(weather(5, 61)));
  check("snow at -2 degrees: no ice", !iceRisk(weather(-2, 71)));
}

// The choice of lines on the weather screen (setting "miniWeatherLines").
static void testLines() {
  check("all four lines are the default set",
        kWeatherAllLines == 15 && validWeatherLines(kWeatherAllLines));
  check("no line at all is allowed", validWeatherLines(0));
  check("every line has a bit of its own",
        (kWeatherFeels | kWeatherHumidity | kWeatherWind | kWeatherIce) == 15 &&
        kWeatherFeels + kWeatherHumidity + kWeatherWind + kWeatherIce == 15);
  check("an unknown bit is refused", !validWeatherLines(16) && !validWeatherLines(255));
  check("a negative number is refused", !validWeatherLines(-1));
}

static void testUrl() {
  char url[320];
  check("the longest address fits its buffer",
        weatherUrl(-89.99999f, -179.99999f, url, sizeof url, 3));
  check("the address asks for wind in metres per second",
        std::strstr(url, "wind_speed_10m") && std::strstr(url, "wind_speed_unit=ms"));
  std::printf("address length: %u of %u\n", unsigned(std::strlen(url)), unsigned(sizeof url));
}

int main() {
  testParse();
  testCachePreservation();
  testIce();
  testLines();
  testUrl();
  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
