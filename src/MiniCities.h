#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef ARDUINO
#include <pgmspace.h>
#endif
#include "MiniDecimal.h"     // formatDecimal()
#include "MiniFlashText.h"   // USP_SNPRINTF()
namespace uspmini {
enum class Language : uint8_t { En, Uk, Ru };
// Settings keep a numeric index. Preserve the order across firmware updates.
// Four offsets delimit the three labels, in Language order, without padding.
struct City {
  float lat, lon;
  uint16_t offsets[4];
};
constexpr unsigned kCityCount=26;
constexpr unsigned kCityLabelSize=32;

namespace citydata {
struct Source { const char* names[3]; float lat, lon; };
constexpr unsigned labelBytes(const Source (&rows)[kCityCount]) {
  unsigned n=0;
  for(const auto& row:rows)
    for(const char* text:row.names)
      while(*text++)++n;
  return n;
}

template<unsigned N> struct Table {
  City entries[kCityCount];
  char labels[N];
  constexpr Table(const Source (&rows)[kCityCount]):entries{},labels{} {
    unsigned pos=0;
    for(unsigned i=0;i<kCityCount;++i){
      City& c=entries[i];
      c.lat=rows[i].lat;
      c.lon=rows[i].lon;
      for(unsigned j=0;j<3;++j){
        c.offsets[j]=pos;
        for(const char* p=rows[i].names[j];*p;++p)labels[pos++]=*p;
      }
      c.offsets[3]=pos;
    }
  }
};

// Only the packed table is needed at runtime. No pointers into RAM or
// per-city string buffers are stored in the firmware.
inline const auto& table() {
  static constexpr Source rows[] = {
    {{"Kyiv","Київ","Киев"},50.45f,30.52f},
    {{"Vinnytsia","Вінниця","Винница"},49.23f,28.47f},
    {{"Lutsk","Луцьк","Луцк"},50.75f,25.34f},
    {{"Dnipro","Дніпро","Днепр"},48.46f,35.05f},
    {{"Donetsk","Донецьк","Донецк"},48.00f,37.80f},
    {{"Zhytomyr","Житомир","Житомир"},50.25f,28.66f},
    {{"Uzhhorod","Ужгород","Ужгород"},48.62f,22.30f},
    {{"Zaporizhzhia","Запоріжжя","Запорожье"},47.84f,35.14f},
    {{"Ivano-Frankivsk","Івано-Франківськ","Ивано-Франковск"},48.92f,24.71f},
    {{"Kropyvnytskyi","Кропивницький","Кропивницкий"},48.51f,32.26f},
    {{"Luhansk","Луганськ","Луганск"},48.57f,39.31f},
    {{"Lviv","Львів","Львов"},49.84f,24.03f},
    {{"Mykolaiv","Миколаїв","Николаев"},46.97f,31.99f},
    {{"Odesa","Одеса","Одесса"},46.48f,30.73f},
    {{"Poltava","Полтава","Полтава"},49.59f,34.55f},
    {{"Rivne","Рівне","Ровно"},50.62f,26.25f},
    {{"Sumy","Суми","Сумы"},50.91f,34.80f},
    {{"Ternopil","Тернопіль","Тернополь"},49.55f,25.59f},
    {{"Kharkiv","Харків","Харьков"},49.99f,36.23f},
    {{"Kherson","Херсон","Херсон"},46.64f,32.62f},
    {{"Khmelnytskyi","Хмельницький","Хмельницкий"},49.42f,26.98f},
    {{"Cherkasy","Черкаси","Черкассы"},49.44f,32.06f},
    {{"Chernivtsi","Чернівці","Черновцы"},48.29f,25.94f},
    {{"Chernihiv","Чернігів","Чернигов"},51.50f,31.29f},
    {{"Simferopol","Сімферополь","Симферополь"},44.95f,34.10f},
    {{"Sevastopol","Севастополь","Севастополь"},44.61f,33.52f},
  };
  static_assert(sizeof(rows)/sizeof(rows[0])==kCityCount,"City index count");
  static_assert(labelBytes(rows)<=UINT16_MAX,"City name offset overflow");
  static constexpr Table<labelBytes(rows)> data USP_FLASH {rows};
  return data;
}
}  // namespace citydata

inline bool validCity(int index) { return index>=0 && unsigned(index)<kCityCount; }
inline City city(unsigned index) {
  City out;
  const auto* entry=citydata::table().entries+(validCity(index)?index:0);
#ifdef ARDUINO
  memcpy_P(&out,entry,sizeof(out));
#else
  memcpy(&out,entry,sizeof(out));
#endif
  return out;
}

// Offsets are copied into RAM by city(). Names may start at unaligned
// flash addresses, so only read through the platform flash helper.
template<size_t N>
inline void cityLabel(const City& c,Language lang,char (&out)[N]) {
  const unsigned i=lang==Language::Uk?1:lang==Language::Ru?2:0;
  const unsigned len=c.offsets[i+1]-c.offsets[i];
  const unsigned n=len<N?len:N-1;
  const char* src=citydata::table().labels+c.offsets[i];
#ifdef ARDUINO
  memcpy_P(out,src,n);
#else
  memcpy(out,src,n);
#endif
  out[n]=0;
}
// The longest forecast the panel can ask for, keep and show.
constexpr int kForecastDaysMax=5;
inline bool validForecastDays(int days) {
  return days==0 || days==2 || days==3 || days==kForecastDaysMax;
}
// Lines of the weather screen that the owner can switch off (setting
// "miniWeatherLines", one bit a line, all on by default). Switching one
// off only hides it: these values come in the same answer as the
// temperature. The air quality line has its own switch ("miniAirOn"),
// because it needs a request of its own.
constexpr uint8_t kWeatherFeels=1,kWeatherHumidity=2,kWeatherWind=4,kWeatherIce=8;
constexpr uint8_t kWeatherAllLines=kWeatherFeels|kWeatherHumidity|kWeatherWind|kWeatherIce;
inline bool validWeatherLines(int lines) { return lines>=0 && lines<=kWeatherAllLines; }
// At -90.00000, -180.00000 the URL including NUL takes 221 bytes
// for current conditions or 278 with a forecast (2, 3 or 5 days).
constexpr unsigned weatherUrlCapacity(int days) { return days ? 280 : 224; }
inline bool weatherUrl(float lat,float lon,char* out,unsigned capacity,int days=0) {
  if (!(lat>=-90 && lat<=90 && lon>=-180 && lon<=180) || !validForecastDays(days)) return false;
  char north[kCoordinateSize],east[kCoordinateSize];
  formatDecimal(north,sizeof(north),lat,5);
  formatDecimal(east,sizeof(east),lon,5);
  const int n=USP_SNPRINTF(out,capacity,
      "https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s"
      "&current=temperature_2m,relative_humidity_2m,apparent_temperature,weather_code"
      ",wind_speed_10m&wind_speed_unit=ms"
      "%s&forecast_days=%d&timezone=auto",north,east,
      days?"&daily=weather_code,temperature_2m_max,temperature_2m_min":"",
      days?days:1);
  return n>0 && unsigned(n)<capacity;
}
}
