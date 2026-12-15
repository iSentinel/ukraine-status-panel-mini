#pragma once
#include <stdint.h>
#include "MiniPowerTrustPolicy.h"
#include "MiniWeatherTrust.h"

namespace uspmini {
enum class TlsAdmissionStage : uint8_t {
  None, PreTrust, TrustEmpty, PostTrust, Admitted
};

// Each service retains its own last attempt. No dynamic allocation.
struct TlsGateReceipt {
  uint32_t preFree=0, preBlock=0, postFree=0, postBlock=0;
  uint32_t preNeed=0, postNeed=0, blockNeed=0;
  uint16_t roots=0;
  TlsAdmissionStage stage=TlsAdmissionStage::None;

  void before(uint32_t free,uint32_t block,uint32_t need,uint32_t minimum) {
    preFree=free;preBlock=block;preNeed=need;blockNeed=minimum;
    stage=TlsAdmissionStage::PreTrust;
  }
  void after(uint32_t free,uint32_t block,uint32_t need,uint16_t count) {
    postFree=free;postBlock=block;postNeed=need;roots=count;
    stage=count?TlsAdmissionStage::PostTrust:TlsAdmissionStage::TrustEmpty;
  }
  void admit(){stage=TlsAdmissionStage::Admitted;}
};
struct TlsAdmission : TlsGateReceipt {
  PowerTrustProfile profile=PowerTrustProfile::Full;
};
struct WeatherAdmission : TlsGateReceipt {
  WeatherTrustProfile profile=WeatherTrustProfile::X1;
};
inline const char* admissionName(TlsAdmissionStage stage) {
  switch(stage){
    case TlsAdmissionStage::PreTrust:return "pre-trust";
    case TlsAdmissionStage::TrustEmpty:return "trust-empty";
    case TlsAdmissionStage::PostTrust:return "post-trust";
    case TlsAdmissionStage::Admitted:return "admitted";
    default:return "not-attempted";
  }
}
} // namespace uspmini
