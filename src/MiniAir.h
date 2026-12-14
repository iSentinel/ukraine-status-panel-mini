#pragma once
// Air quality line of the weather screen (optional, off by default).
//
// Once an hour the panel asks Open-Meteo Air Quality about the place of the
// weather screen and keeps two numbers: the European air quality index
// (worked out by the service from the hourly values of five pollutants)
// and the fine dust PM2.5. The screen shows one word for the index, such as
// "ПОВІТРЯ: ДОБРЕ"; the numbers are in the web page.
//
// The numbers come from a forecast model (CAMS, one value for a square of
// about 11 km), not from a sensor near the house: the smoke of one local
// fire may not show in them.
#include <ArduinoJson.h>
#include <stdint.h>
#include <stdio.h>
#ifdef ARDUINO
#include <pgmspace.h>
#endif
#include "MiniData.h"   // number()

namespace uspmini {
// Values older than this are no longer shown (3 hours without a good answer).
constexpr uint32_t kAirFreshMs = 3UL * 3600 * 1000;
// The service works the values out once an hour, so an answer kept by a
// cache for up to an hour is still the current one.
constexpr uint32_t kAirMaxAgeSec = 3600;
constexpr unsigned kAirUrlSize = 160;   // room for the longest request address

struct Air {
  uint16_t index = 0;   // European air quality index: 0 is clean air
  float pm25 = -1;      // fine dust PM2.5, micrograms in a cubic metre; -1: none
};

// The six steps of the European index, from the cleanest air to the worst.
enum class AirLevel : uint8_t { Good, Fair, Moderate, Poor, VeryPoor, Hazardous };

// The step an index belongs to: a new step every 20 points, and everything
// from 100 up is the last one.
inline AirLevel airLevel(unsigned index) {
  return index >= 100 ? AirLevel::Hazardous : AirLevel(index / 20);
}

// The request address; the two "%.5f" stand for the latitude and longitude.
#define USP_AIR_URL_FORMAT \
  "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=%.5f" \
  "&longitude=%.5f&current=european_aqi,pm2_5"

// Write the request address for a place into `out`. False when the place
// is not on the globe or the address does not fit.
inline bool airUrl(float lat, float lon, char* out, unsigned capacity) {
  if (!(lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180)) return false;
#ifdef ARDUINO
  // On the panel the address text stays in flash: on the ESP8266 a plain
  // text constant would take RAM all the time.
  const int n = snprintf_P(out, capacity, PSTR(USP_AIR_URL_FORMAT), double(lat), double(lon));
#else
  const int n = snprintf(out, capacity, USP_AIR_URL_FORMAT, double(lat), double(lon));
#endif
  return n > 0 && unsigned(n) < capacity;
}

// Read the answer. The index is needed; PM2.5 is an extra and is left at
// -1 when the answer has none. False (and `out` unchanged) without an index.
inline bool parseAir(JsonVariantConst root, Air& out) {
  const auto current = root["current"].as<JsonObjectConst>();
  float index = 0;
  Air next;
  if (!number(current["european_aqi"], 0, 2000, index)) return false;
  next.index = uint16_t(index + 0.5f);
  if (!number(current["pm2_5"], 0, 5000, next.pm25)) next.pm25 = -1;
  out = next;
  return true;
}
}  // namespace uspmini
