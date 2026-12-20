// Check the built-in labels, fallback and the request sizes used by both cities.
#include "MiniCities.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace uspmini;

static void checkCities() {
  static_assert(sizeof(City)<=88,"Review the flash cost of each built-in place");
  for(unsigned i=0;i<kCityCount;++i){
    const City c=city(i);
    assert(*c.en && std::memchr(c.en,0,sizeof(c.en)));
    assert(*c.uk && std::memchr(c.uk,0,sizeof(c.uk)));
    assert(*c.ru && std::memchr(c.ru,0,sizeof(c.ru)));
    assert(std::fabs(c.lat)<=90 && std::fabs(c.lon)<=180);
  }
  const City fallback=city(kCityCount);
  assert(!std::strcmp(fallback.en,"Kyiv"));
  const City longest=city(8);
  assert(!std::strcmp(longest.en,"Ivano-Frankivsk"));
  assert(!std::strcmp(longest.uk,"Івано-Франківськ"));
  assert(!std::strcmp(longest.ru,"Ивано-Франковск"));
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
  std::puts("PASS: built-in city storage and forecast URL bounds");
}
