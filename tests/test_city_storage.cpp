// Check the built-in labels, fallback and the request sizes used by both cities.
#include "MiniCities.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace uspmini;

static void checkCities() {
  static_assert(sizeof(City)==16,"Check the size of the city index");
  static_assert(sizeof(citydata::table())<=1440,"Review the packed city table budget");
  char label[kCityLabelSize];
  // Baseline from 261ccb4. A saved weatherCity is an index, so moving a
  // row would silently change the place on existing panels.
  uint32_t hash=2166136261u;
  auto add=[&](uint8_t b){hash=(hash^b)*16777619u;};
  auto coordinate=[&](float value){
    uint32_t bits;
    static_assert(sizeof(bits)==sizeof(value),"Expected 32-bit coordinates");
    std::memcpy(&bits,&value,sizeof(bits));
    for(int shift=0;shift<32;shift+=8)add(uint8_t(bits>>shift));
  };
  size_t offset=0;
  for(unsigned i=0;i<kCityCount;++i){
    const City c=city(i);
    assert(std::fabs(c.lat)<=90 && std::fabs(c.lon)<=180);
    for(unsigned j=0;j<3;++j){
      assert(c.offsets[j]==offset && c.offsets[j+1]>offset);
      assert(c.offsets[j+1]<=sizeof(citydata::table().labels));
      const size_t length=c.offsets[j+1]-offset;
      assert(length<sizeof(label));
      cityLabel(c,Language(j),label);
      assert(std::strlen(label)==length);
      for(size_t k=0;k<=length;++k)add(uint8_t(label[k]));
      offset+=length;
    }
    coordinate(c.lat);
    coordinate(c.lon);
  }
  assert(hash==0x3452ddb0u);
  assert(offset==sizeof(citydata::table().labels));
  cityLabel(city(kCityCount),Language::En,label);
  assert(!std::strcmp(label,"Kyiv"));
  const City longest=city(8);
  cityLabel(longest,Language::En,label);
  assert(!std::strcmp(label,"Ivano-Frankivsk"));
  cityLabel(longest,Language::Uk,label);
  assert(!std::strcmp(label,"Івано-Франківськ"));
  cityLabel(longest,Language::Ru,label);
  assert(!std::strcmp(label,"Ивано-Франковск"));
  char small[5];
  cityLabel(longest,Language::En,small);
  assert(!std::strcmp(small,"Ivan"));
}

static void checkUrl(int days) {
  char full[320], compact[weatherUrlCapacity(3)];
  const unsigned size=weatherUrlCapacity(days);
  assert(size<=sizeof(compact));
  assert(weatherUrl(-90,-180,full,sizeof(full),days));
  assert(weatherUrl(-90,-180,compact,size,days));
  assert(!std::strcmp(full,compact));
  assert(!weatherUrl(-90,-180,compact,std::strlen(full),days));
}

int main() {
  checkCities();
  checkUrl(0);
  checkUrl(2);
  checkUrl(3);
  checkUrl(kForecastDaysMax);
  std::puts("PASS: built-in city storage and forecast URL bounds");
}
