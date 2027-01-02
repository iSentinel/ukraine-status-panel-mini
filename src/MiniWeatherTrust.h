#pragma once
#include <stdint.h>

namespace uspmini {
enum class WeatherTrustProfile : uint8_t { X1, Full };
inline const char* weatherTrustName(WeatherTrustProfile profile) {
  return profile==WeatherTrustProfile::X1?"x1":"full";
}

// The Open-Meteo chain currently ends at X1. Use the original bundle
// on the next scheduled poll if a chain cannot be anchored there.
constexpr int kWeatherUntrustedChain=62;
class WeatherTrustPolicy {
 public:
  WeatherTrustProfile profile() const { return profile_; }
  void finish(int http,int tls) {
    if(http<0 && tls==kWeatherUntrustedChain)
      profile_=profile_==WeatherTrustProfile::X1
          ?WeatherTrustProfile::Full:WeatherTrustProfile::X1;
  }
 private:
  WeatherTrustProfile profile_=WeatherTrustProfile::X1;
};

// The server has nothing for what the panel offers: its message "handshake
// failure" (number 40; the TLS library adds 256 to what a server sends).
constexpr int kServerRefusedOffer=256+40;

// Certificates of the alert servers, by the same rule: a short list first
// (MiniClient::alertRoots()), the full one from the next check on after a
// chain the short list cannot check, and back if the full one cannot check it
// either. A server that refuses the offer counts as well: Kyiv Digital would
// do so when it no longer has the RSA certificate that goes with its short
// list. A check refused for lack of memory changes nothing.
class AlertTrustPolicy {
 public:
  bool full() const { return rule_.profile()==WeatherTrustProfile::Full; }
  void finish(int http,int tls) {
    rule_.finish(http,tls==kServerRefusedOffer?kWeatherUntrustedChain:tls);
  }
 private:
  WeatherTrustPolicy rule_;
};

// Certificates for a file asked every few hours from GitHub (the fuel
// prices, the sports calendar): X1 first; the full list only for the one
// request right after a chain X1 could not check (TLS error 62), then X1
// again. So a request with the full list that the memory check refuses
// never keeps the full list for good, and there is never more than one
// extra request per regular one.
class DataFileTrustPolicy {
 public:
  WeatherTrustProfile profile() const { return profile_; }
  void finish(int http,int tls) {
    if(profile_==WeatherTrustProfile::Full)profile_=WeatherTrustProfile::X1;
    else if(http<0 && tls==kWeatherUntrustedChain)profile_=WeatherTrustProfile::Full;
  }
 private:
  WeatherTrustProfile profile_=WeatherTrustProfile::X1;
};
} // namespace uspmini
