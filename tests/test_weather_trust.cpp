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
  // Alert servers: the short list first; the full one stays while it works.
  AlertTrustPolicy alert;
  assert(!alert.full());
  alert.finish(0,0);            // refused for memory: nothing is learned
  alert.finish(-1,54);          // another TLS error
  alert.finish(200,0);
  assert(!alert.full());
  alert.finish(-1,62);          // this chain does not end at the short list
  assert(alert.full());
  for(int status : {200,0,-1,503})alert.finish(status,0);
  assert(alert.full());
  alert.finish(-1,62);          // not trusted by the full list either
  assert(!alert.full());
  alert.finish(-1,296);         // the server has nothing for this offer
  assert(alert.full());
  alert.finish(-1,296);         // nor for the offer that goes with the full list
  assert(!alert.full());
  std::puts("PASS: weather and alert trust fallback, retained receipt and independent power policy");
}
