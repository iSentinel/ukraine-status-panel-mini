#pragma once
#include <ArduinoJson.h>
#include "MiniFlashText.h"   // USP_KEY(): JSON keys kept in flash
#include <stdint.h>
#include <math.h>
#include "MiniThreat.h"
#include "MiniCities.h"
#include "MiniWeatherCodes.h"

namespace uspmini {
struct Day {
  float high = 0, low = 0;
  uint8_t code = 0;
  char date[6]={};
};
struct Weather {
  float temp = 0, feels = 0, humidity = 0;
  float wind = -1;          // metres per second; -1 when the answer has none
  uint8_t code = 0;
  uint8_t forecastDays=0;
  Day days[kForecastDaysMax];
};

inline bool number(JsonVariantConst v, float low, float high, float& out) {
  if (!v.is<float>()) return false;
  const float value = v.as<float>();
  if (!isfinite(value) || value < low || value > high) return false;
  out = value;
  return true;
}

inline bool code(JsonVariantConst v, uint8_t& out) {
  if (!v.is<int>()) return false;
  const int n = v.as<int>();
  if (n < 0 || n > 99) return false;
  out = static_cast<uint8_t>(n);
  return true;
}

inline bool parseAlert(JsonVariantConst root, bool& active, uint8_t& threats) {
  const auto c = root[USP_KEY("current")].as<JsonObjectConst>();
  if (c.isNull() || !c[USP_KEY("state")].is<int>() ||
      !c[USP_KEY("created_at")].is<const char*>() ||
      !c[USP_KEY("causes")].is<JsonArrayConst>()) return false;
  const int state = c[USP_KEY("state")].as<int>();
  const auto causes = c[USP_KEY("causes")].as<JsonArrayConst>();
  if (state != 0 && state != 1) return false;
  if (state == 0 && causes.size() != 0) return false;
  uint8_t bits=0;
  for (auto cause : causes) {
    if (!cause.is<const char*>()) return false;
    bits |= threatBits(cause.as<const char*>());
  }
  active = state == 1;
  threats=active?bits:0;
  return true;
}

inline bool forecastDate(JsonVariantConst value,char (&out)[6]) {
  if(!value.is<const char*>())return false;
  const char* p=value.as<const char*>();
  if(!p || strlen(p)!=10 || p[4]!='-' || p[7]!='-')return false;
  for(int i=0;i<10;++i)if(i!=4 && i!=7 && (p[i]<'0'||p[i]>'9'))return false;
  const int year=(p[0]-'0')*1000+(p[1]-'0')*100+(p[2]-'0')*10+p[3]-'0';
  const int month=(p[5]-'0')*10+p[6]-'0',day=(p[8]-'0')*10+p[9]-'0';
  const int lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
  if(month<1 || month>12 || day<1)return false;
  const bool leap=year%4==0 && (year%100!=0 || year%400==0);
  if(day>lengths[month-1]+(month==2 && leap))return false;
  out[0]=p[8];out[1]=p[9];out[2]='.';out[3]=p[5];out[4]=p[6];out[5]=0;
  return true;
}
/**
 * True when roads and pavements can be icy now: freezing rain or freezing
 * drizzle (Open-Meteo codes 56, 57, 66, 67), or rain or drizzle while the
 * air is at +1 degree or colder. Snow alone is not counted.
 */
inline bool iceRisk(const Weather& w) {
  if (w.code==56 || w.code==57 || w.code==66 || w.code==67) return true;
  const Condition kind = condition(w.code);
  return (kind==Condition::Rain || kind==Condition::Drizzle) && w.temp <= 1;
}
inline bool parseWeather(JsonVariantConst root, Weather& out,int days=0) {
  if(!validForecastDays(days))return false;
  const auto c = root[USP_KEY("current")].as<JsonObjectConst>();
  const auto d = root[USP_KEY("daily")].as<JsonObjectConst>();
  Weather next;
  if (!number(c[USP_KEY("temperature_2m")], -90, 70, next.temp) ||
      !number(c[USP_KEY("apparent_temperature")], -100, 90, next.feels) ||
      !number(c[USP_KEY("relative_humidity_2m")], 0, 100, next.humidity) ||
      !code(c[USP_KEY("weather_code")], next.code)) return false;
  // The wind is an extra: weather without it is still shown.
  if (!number(c[USP_KEY("wind_speed_10m")], 0, 120, next.wind)) next.wind = -1;
  if(days==0){out=next;return true;}
  const auto hi = d[USP_KEY("temperature_2m_max")].as<JsonArrayConst>();
  const auto lo = d[USP_KEY("temperature_2m_min")].as<JsonArrayConst>();
  const auto codes = d[USP_KEY("weather_code")].as<JsonArrayConst>();
  const auto dates = d[USP_KEY("time")].as<JsonArrayConst>();
  if (hi.size()!=unsigned(days) || lo.size()!=unsigned(days) || codes.size()!=unsigned(days) || dates.size()!=unsigned(days))
    return false;
  next.forecastDays=uint8_t(days);
  for (unsigned i=0; i<unsigned(days); ++i) {
    Day& day = next.days[i];
    if (!forecastDate(dates[i],day.date) || !number(hi[i], -90, 70, day.high) ||
        !number(lo[i], -90, 70, day.low) || day.low > day.high ||
        !code(codes[i], day.code)) return false;
  }
  out = next;
  return true;
}
}
