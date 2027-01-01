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
#include "MiniData.h"   // number()
#include "MiniDecimal.h"     // formatDecimal()
#include "MiniFlashText.h"   // USP_SNPRINTF()

namespace uspmini {
// Values older than this are no longer shown (3 hours without a good answer).
constexpr uint32_t kAirFreshMs = 3UL * 3600 * 1000;
// The service works the values out once an hour, so an answer kept by a
// cache for up to an hour is still the current one.
constexpr uint32_t kAirMaxAgeSec = 3600;
constexpr unsigned kAirUrlSize = 128;   // room for the longest request address
constexpr unsigned kAirTimeSize = 17;   // "2026-12-15T13:00" and the end byte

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

// Write the request address for a place into `out`. False when the place
// is not on the globe or the address does not fit.
inline bool airUrl(float lat, float lon, char* out, unsigned capacity) {
  if (!(lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180)) return false;
  char north[kCoordinateSize], east[kCoordinateSize];
  formatDecimal(north, sizeof(north), lat, 5);
  formatDecimal(east, sizeof(east), lon, 5);
  const int n = USP_SNPRINTF(out, capacity,
      "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=%s"
      "&longitude=%s&current=european_aqi,pm2_5", north, east);
  return n > 0 && unsigned(n) < capacity;
}

// Read the answer. The index is needed; PM2.5 is an extra and is left at
// -1 when the answer has none. Returns "" when the values were taken, or a
// short English reason, kept in flash (then `out` is unchanged): no index in
// the answer, or both numbers are zero.
inline const char* parseAir(JsonVariantConst root, Air& out) {
  const auto current = root[USP_KEY("current")].as<JsonObjectConst>();
  float index = 0;
  Air next;
  if (!number(current[USP_KEY("european_aqi")], 0, 2000, index)) return PSTR("no air index");
  next.index = uint16_t(index + 0.5f);
  if (!number(current[USP_KEY("pm2_5")], 0, 5000, next.pm25)) next.pm25 = -1;
  // For an hour without values the service answers with zeros. Air with no
  // fine dust at all does not exist, so two zeros mean "no data".
  if (next.index == 0 && next.pm25 == 0) return PSTR("air values all zero");
  out = next;
  return "";
}

// True when `text` is exactly an hour as the service writes it in UTC:
// "2026-12-15T13:00" (digits, with "-", "T" and ":" in their places).
inline bool airTimeText(const char* text) {
  // The mark that stands at each place; 0 means a digit. Worked out here
  // rather than kept as a text, which would take RAM on the ESP8266.
  for (unsigned i = 0; i < kAirTimeSize - 1; ++i) {
    const char mark = i == 4 || i == 7 ? '-' : i == 10 ? 'T' : i == 13 ? ':' : 0;
    const char c = text[i];
    const bool ok = mark ? c == mark : (c >= '0' && c <= '9');
    if (!ok) return false;   // also stops at the end of a shorter text
  }
  return text[kAirTimeSize - 1] == 0;   // nothing after it, no time zone
}

// Copy the hour the answer is about ("2026-12-15T13:00", the "time" of
// "current") into `out` (kAirTimeSize bytes), so the web page can show
// which hour the service answered for. Any other text, or none, gives an
// empty text: the status page never shows a cut or unexpected time.
inline void readAirTime(JsonVariantConst root, char (&out)[kAirTimeSize]) {
  const char* hour = root[USP_KEY("current")][USP_KEY("time")] | "";
  if (!airTimeText(hour)) hour = "";
  USP_SNPRINTF(out, sizeof(out), "%s", hour);
}
}  // namespace uspmini
