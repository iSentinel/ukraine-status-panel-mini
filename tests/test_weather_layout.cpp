#include <cassert>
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
}
