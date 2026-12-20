#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef ARDUINO
#include <pgmspace.h>
#endif
#include "MiniFlashText.h"   // USP_SNPRINTF()
namespace uspmini {
enum class Language : uint8_t { En, Uk, Ru };
struct alignas(4) City { char id[20]; char en[20]; char uk[40]; char ru[40]; float lat; float lon; };
inline const City* cities() {
#ifdef ARDUINO
  static const City table[] PROGMEM = {
#else
  static const City table[] = {
#endif
    {"kyiv","Kyiv","Київ","Киев",50.45f,30.52f},
    {"vinnytsia","Vinnytsia","Вінниця","Винница",49.23f,28.47f},
    {"lutsk","Lutsk","Луцьк","Луцк",50.75f,25.34f},
    {"dnipro","Dnipro","Дніпро","Днепр",48.46f,35.05f},
    {"donetsk","Donetsk","Донецьк","Донецк",48.00f,37.80f},
    {"zhytomyr","Zhytomyr","Житомир","Житомир",50.25f,28.66f},
    {"uzhhorod","Uzhhorod","Ужгород","Ужгород",48.62f,22.30f},
    {"zaporizhzhia","Zaporizhzhia","Запоріжжя","Запорожье",47.84f,35.14f},
    {"ivano-frankivsk","Ivano-Frankivsk","Івано-Франківськ","Ивано-Франковск",48.92f,24.71f},
    {"kropyvnytskyi","Kropyvnytskyi","Кропивницький","Кропивницкий",48.51f,32.26f},
    {"luhansk","Luhansk","Луганськ","Луганск",48.57f,39.31f},
    {"lviv","Lviv","Львів","Львов",49.84f,24.03f},
    {"mykolaiv","Mykolaiv","Миколаїв","Николаев",46.97f,31.99f},
    {"odesa","Odesa","Одеса","Одесса",46.48f,30.73f},
    {"poltava","Poltava","Полтава","Полтава",49.59f,34.55f},
    {"rivne","Rivne","Рівне","Ровно",50.62f,26.25f},
    {"sumy","Sumy","Суми","Сумы",50.91f,34.80f},
    {"ternopil","Ternopil","Тернопіль","Тернополь",49.55f,25.59f},
    {"kharkiv","Kharkiv","Харків","Харьков",49.99f,36.23f},
    {"kherson","Kherson","Херсон","Херсон",46.64f,32.62f},
    {"khmelnytskyi","Khmelnytskyi","Хмельницький","Хмельницкий",49.42f,26.98f},
    {"cherkasy","Cherkasy","Черкаси","Черкассы",49.44f,32.06f},
    {"chernivtsi","Chernivtsi","Чернівці","Черновцы",48.29f,25.94f},
    {"chernihiv","Chernihiv","Чернігів","Чернигов",51.50f,31.29f},
    {"simferopol","Simferopol","Сімферополь","Симферополь",44.95f,34.10f},
    {"sevastopol","Sevastopol","Севастополь","Севастополь",44.61f,33.52f},
  };
  return table;
}
constexpr unsigned kCityCount=26;
inline bool validCity(int index) { return index>=0 && unsigned(index)<kCityCount; }
inline City city(unsigned index) {
  City out;
  const auto* entry=cities()+(validCity(index)?index:0);
#ifdef ARDUINO
  memcpy_P(&out,entry,sizeof(out));
#else
  memcpy(&out,entry,sizeof(out));
#endif
  return out;
}
inline bool validForecastDays(int days) { return days==0 || days==2 || days==3; }
// Lines of the weather screen that the owner can switch off (setting
// "miniWeatherLines", one bit a line, all on by default). Switching one
// off only hides it: these values come in the same answer as the
// temperature. The air quality line has its own switch ("miniAirOn"),
// because it needs a request of its own.
constexpr uint8_t kWeatherFeels=1,kWeatherHumidity=2,kWeatherWind=4,kWeatherIce=8;
constexpr uint8_t kWeatherAllLines=kWeatherFeels|kWeatherHumidity|kWeatherWind|kWeatherIce;
inline bool validWeatherLines(int lines) { return lines>=0 && lines<=kWeatherAllLines; }
// At -90.00000, -180.00000 the URL including NUL takes 221 bytes
// for current conditions or 278 with the two/three-day forecast.
constexpr unsigned weatherUrlCapacity(int days) { return days ? 280 : 224; }
inline bool weatherUrl(float lat,float lon,char* out,unsigned capacity,int days=0) {
  if (!(lat>=-90 && lat<=90 && lon>=-180 && lon<=180) || !validForecastDays(days)) return false;
  const int n=USP_SNPRINTF(out,capacity,
      "https://api.open-meteo.com/v1/forecast?latitude=%.5f&longitude=%.5f"
      "&current=temperature_2m,relative_humidity_2m,apparent_temperature,weather_code"
      ",wind_speed_10m&wind_speed_unit=ms"
      "%s&forecast_days=%d&timezone=auto",double(lat),double(lon),
      days?"&daily=weather_code,temperature_2m_max,temperature_2m_min":"",
      days?days:1);
  return n>0 && unsigned(n)<capacity;
}
}
