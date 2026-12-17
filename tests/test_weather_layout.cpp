#include <cassert>
#include <cstdio>
#include <cstring>
#include "MiniRotation.h"
using namespace uspmini;
int main() {
  constexpr auto both=kTimePageMask|kWeatherPageMask|kWeather2PageMask;
  static_assert(weatherRotationMask(both,0)==both);
  static_assert(weatherRotationMask(both,1)==(kTimePageMask|kWeatherPageMask));
  static_assert(weatherRotationMask(both,2)==(kTimePageMask|kWeatherPageMask));
  static_assert(weatherRotationMask(both,255)==both);
  static_assert(weatherRotationMask(kWeather2PageMask,2)==kWeather2PageMask);
  static_assert(weatherRotationMask(kWeatherPageMask,1)==kWeatherPageMask);
  assert(screenCount(weatherRotationMask(both,1))==2);
  assert(screenCount(weatherRotationMask(both,0))==3);
  // A temperature just below zero is shown as "+0", never "-0" (seen on
  // the Ultra at -0.3 degrees); other values round as before.
  const float temps[]={-0.4f,0.0f,0.4f,-0.6f,-3.2f,2.5f};
  const char* shown[]={"+0","+0","+0","-1","-3","+3"};
  for(int i=0;i<6;++i) {
    char text[8];
    std::snprintf(text,sizeof(text),"%+.0f",shownDegrees(temps[i]));
    assert(std::strcmp(text,shown[i])==0);
  }
}
