#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "MiniTlsAdmission.h"
using namespace uspmini;

int main() {
  WeatherTrustPolicy weather;
  PowerTrustPolicy power;
  WeatherAdmission last;
  static_assert(sizeof(last)<=32,"keep weather receipt bounded");
  for(auto profile : {WeatherTrustProfile::X1,WeatherTrustProfile::Full}) {
    assert(weather.profile()==profile);
    last.profile=weather.profile();
    for(int status : {0,200,403,429,503})weather.finish(status,62);
    for(int tls : {0,-1,52,54,56,61,63,64})weather.finish(-1,tls);
    assert(weather.profile()==profile);
    weather.finish(-1,62);
    assert(weather.profile()!=profile && last.profile==profile);
    assert(power.profile()==PowerTrustProfile::Compact);
  }
  std::puts("PASS: weather trust fallback, retained receipt and independent power policy");
}
