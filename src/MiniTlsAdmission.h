#pragma once
#include <stdint.h>
#include "MiniPowerTrustPolicy.h"

namespace uspmini {
enum class TlsAdmissionStage : uint8_t {
  None, PreTrust, TrustEmpty, PostTrust, Admitted
};

// Only a power request retains this receipt. No dynamic allocation.
struct TlsAdmission {
  uint32_t preFree=0, preBlock=0, postFree=0, postBlock=0;
  uint32_t preNeed=0, postNeed=0, blockNeed=0;
  uint16_t roots=0;
  TlsAdmissionStage stage=TlsAdmissionStage::None;
  PowerTrustProfile profile=PowerTrustProfile::Full;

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
