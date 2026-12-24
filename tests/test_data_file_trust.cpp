// The choice of certificates for the fuel prices and the sports calendar
// on the ESP8266 (DataFileTrustPolicy, src/MiniWeatherTrust.h): X1 first,
// the full list only for the one request after a chain X1 could not check
// (TLS error 62), then X1 again, whatever that request gave.
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "MiniWeatherTrust.h"
using namespace uspmini;

int main() {
  DataFileTrustPolicy trust;
  assert(trust.profile() == WeatherTrustProfile::X1);
  // Good answers, HTTP errors, other TLS errors and memory refusals
  // (HTTP 0) keep X1.
  for (int http : {200, 404, 403, 429, 0}) trust.finish(http, 0);
  for (int tls : {0, -1, 52, 54, 56, 61, 63, 64}) trust.finish(-1, tls);
  assert(trust.profile() == WeatherTrustProfile::X1);
  // A chain X1 cannot check: the next request loads the full list.
  trust.finish(-1, kWeatherUntrustedChain);
  assert(trust.profile() == WeatherTrustProfile::Full);
  // That request is refused by the memory check: back to X1 at once.
  trust.finish(0, 0);
  assert(trust.profile() == WeatherTrustProfile::X1);
  // Again error 62, then the full list works: back to X1 too.
  trust.finish(-1, kWeatherUntrustedChain);
  trust.finish(200, 0);
  assert(trust.profile() == WeatherTrustProfile::X1);
  // Error 62 also with the full list: still back to X1, never stuck.
  trust.finish(-1, kWeatherUntrustedChain);
  trust.finish(-1, kWeatherUntrustedChain);
  assert(trust.profile() == WeatherTrustProfile::X1);
  std::puts("PASS: data file trust: X1 first, full list for one request only");
}
