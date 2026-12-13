#pragma once
#include <stdint.h>
namespace uspmini {
enum class PowerTrustProfile : uint8_t { Full, Compact };
inline const char* powerTrustName(PowerTrustProfile profile) {
  return profile==PowerTrustProfile::Compact?"ye1-x2":"full";
}
// BearSSL reports BR_ERR_X509_NOT_TRUSTED as 62. The target asserts this
// binding; no other validation, memory or HTTP error triggers a fallback.
constexpr int kPowerUntrustedChain=62;
class PowerTrustPolicy {
 public:
  PowerTrustProfile profile() const { return profile_; }
  // Return true when the caller must discard the cached TLS session.
  // Only choose the next profile: the existing PowerPoll owns all delays.
  bool finish(bool received,int http,int tls) {
    const auto previous=profile_;
    if(!received){
      if(profile_==PowerTrustProfile::Full)profile_=PowerTrustProfile::Compact;
      else if(http<0&&tls==kPowerUntrustedChain)profile_=PowerTrustProfile::Full;
    }
    return previous!=profile_;
  }
 private:
  PowerTrustProfile profile_=PowerTrustProfile::Compact;
};
}
