#pragma once
#include <stdint.h>
namespace uspmini {
enum class ScreenAction : uint8_t { None, Next, First };

// Nonblocking, deliberately conservative. Raw touch values fall on classic ESP32.
// Establish an idle baseline first; do not update it while a touch is present.
// Physical calibration and enabling are separate qualification gates.
class TouchPolicy {
 public:
  ScreenAction sample(uint32_t now,uint32_t raw) {
    if(!raw || raw>65535u){reset();return ScreenAction::None;}
    if(sampled_ && uint32_t(now-last_)>250u) reset();
    if(sampled_ && uint32_t(now-last_)<20u) return ScreenAction::None;
    sampled_=true;last_=now;
    if(count_<32){
      if(count_ && (raw*100u<baseline_*90u || raw*100u>baseline_*110u)){
        count_=0;sum_=0;
      }
      sum_+=raw; ++count_; baseline_=sum_/count_;
      return ScreenAction::None;
    }
    const bool down=raw*100u<baseline_*(pressed_?92u:85u);
    if(down!=candidate_){candidate_=down;changed_=now;}
    if(candidate_!=pressed_ && uint32_t(now-changed_)>=60u){
      pressed_=candidate_;
      if(pressed_){at_=now;return ScreenAction::None;}
      const uint32_t held=uint32_t(now-at_);
      if(held>=1000u && held<=5000u) return ScreenAction::First;
      if(held>=80u && held<1000u) return ScreenAction::Next;
    }
    if(!pressed_ && !candidate_ && raw*100u>=baseline_*95u &&
       raw*100u<=baseline_*105u)
      baseline_=(baseline_*31u+raw+16u)/32u;
    return ScreenAction::None;
  }
  void reset(){*this=TouchPolicy{};}
  bool ready() const {return count_==32;}
 private:
  uint32_t sum_=0,baseline_=0,last_=0,changed_=0,at_=0;
  uint8_t count_=0;
  bool sampled_=false,pressed_=false,candidate_=false;
};
} // namespace uspmini
