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
} // namespace uspmini
