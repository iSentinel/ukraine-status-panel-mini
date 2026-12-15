// Air quality line of the weather screen (src/MiniAir.h).
// Build: g++ -std=c++17 -I src -I <ArduinoJson folder> tests/test_air.cpp
#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>
#include "MiniAir.h"

using namespace uspmini;

static int failed = 0;
static void check(const char* what, bool ok) {
  std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok) ++failed;
}

// The reason parseAir() gives for a body ("" when the values were taken).
static const char* reason(const char* body, Air& out) {
  JsonDocument doc;
  if (deserializeJson(doc, body)) return "invalid JSON";
  return parseAir(doc.as<JsonVariantConst>(), out);
}

static bool parse(const char* body, Air& out) { return !reason(body, out)[0]; }

static void testParse() {
  Air air;
  // An answer of the service for Kyiv, as it came on 14 December 2026.
  check("a real answer is read",
        parse("{\"latitude\":50.5,\"longitude\":30.5,\"generationtime_ms\":0.25,"
              "\"utc_offset_seconds\":0,\"timezone\":\"GMT\","
              "\"timezone_abbreviation\":\"GMT\",\"elevation\":169.0,"
              "\"current_units\":{\"time\":\"iso8601\",\"interval\":\"seconds\","
              "\"european_aqi\":\"EAQI\",\"pm2_5\":\"\xce\xbcg/m\xc2\xb3\"},"
              "\"current\":{\"time\":\"2026-12-14T06:00\",\"interval\":3600,"
              "\"european_aqi\":32,\"pm2_5\":10.9}}", air) &&
        air.index == 32 && air.pm25 > 10.8f && air.pm25 < 11.0f);
  check("an index without PM2.5 is still accepted",
        parse("{\"current\":{\"european_aqi\":57}}", air) &&
        air.index == 57 && air.pm25 < 0);
  check("an empty PM2.5 is left out",
        parse("{\"current\":{\"european_aqi\":12,\"pm2_5\":null}}", air) &&
        air.index == 12 && air.pm25 < 0);
  Air kept;
  kept.index = 77;
  check("no index: refused, the old values stay",
        !parse("{\"current\":{\"european_aqi\":null,\"pm2_5\":3.5}}", kept) &&
        kept.index == 77);
  check("an index that cannot be real is refused",
        !parse("{\"current\":{\"european_aqi\":-4}}", kept) &&
        !parse("{\"current\":{\"european_aqi\":90000}}", kept) &&
        !parse("{\"current\":{\"european_aqi\":\"32\"}}", kept));
  check("two zeros mean no data: refused, the old values stay",
        !parse("{\"current\":{\"european_aqi\":0,\"pm2_5\":0.0}}", kept) &&
        kept.index == 77);
  check("a zero index with some dust, or without PM2.5, is still accepted",
        parse("{\"current\":{\"european_aqi\":0,\"pm2_5\":0.4}}", air) &&
        air.index == 0 && parse("{\"current\":{\"european_aqi\":0}}", air));
  check("each refusal names its reason",
        !std::strcmp(reason("{\"current\":{\"european_aqi\":null}}", kept), "no air index") &&
        !std::strcmp(reason("{\"current\":{\"european_aqi\":0,\"pm2_5\":0}}", kept),
                     "air values all zero"));
  check("the error answer of the service is refused",
        !parse("{\"error\":true,\"reason\":\"Latitude must be in range\"}", kept));
}

static void testLevels() {
  check("0 and 19: good", airLevel(0) == AirLevel::Good && airLevel(19) == AirLevel::Good);
  check("20 and 39: fair", airLevel(20) == AirLevel::Fair && airLevel(39) == AirLevel::Fair);
  check("40: moderate", airLevel(40) == AirLevel::Moderate);
  check("60: poor", airLevel(60) == AirLevel::Poor);
  check("80 and 99: very poor",
        airLevel(80) == AirLevel::VeryPoor && airLevel(99) == AirLevel::VeryPoor);
  check("100 and far above: hazardous",
        airLevel(100) == AirLevel::Hazardous && airLevel(2000) == AirLevel::Hazardous);
}

static void testUrl() {
  char url[kAirUrlSize];
  check("the longest address fits its buffer",
        airUrl(-89.99999f, -179.99999f, url, sizeof url));
  std::printf("address length: %u of %u\n", unsigned(std::strlen(url)), unsigned(sizeof url));
  check("the address asks for the index and PM2.5 now",
        std::strstr(url, "current=european_aqi,pm2_5") != nullptr);
  check("a place off the globe gives no address",
        !airUrl(95.0f, 30.5f, url, sizeof url) && !airUrl(50.0f, 181.0f, url, sizeof url));
  char small[40];
  check("a buffer too small is reported", !airUrl(50.45f, 30.52f, small, sizeof small));
}

// The hour readAirTime() keeps for one answer body.
static bool hourIs(const char* body, const char* expected) {
  JsonDocument doc;
  char hour[kAirTimeSize];
  deserializeJson(doc, body);
  readAirTime(doc.as<JsonVariantConst>(), hour);
  return !std::strcmp(hour, expected);
}

static void testTime() {
  check("the hour of the answer is kept",
        hourIs("{\"current\":{\"time\":\"2026-12-15T13:00\"}}", "2026-12-15T13:00"));
  check("a time with a time zone is not shown",
        hourIs("{\"current\":{\"time\":\"2026-12-15T13:00+02:00\"}}", ""));
  check("a shorter or odd text is not shown",
        hourIs("{\"current\":{\"time\":\"2026-12-15\"}}", "") &&
        hourIs("{\"current\":{\"time\":\"2026-12-15 13:00\"}}", "") &&
        hourIs("{\"current\":{\"time\":\"\xd0\x9f" "026-12-15T13:00\"}}", ""));
  check("no time text: empty",
        hourIs("{\"current\":{\"time\":5}}", "") && hourIs("{}", ""));
}

int main() {
  testParse();
  testTime();
  testLevels();
  testUrl();
  std::puts(failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
