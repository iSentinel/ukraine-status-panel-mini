#pragma once
#include <stdint.h>

namespace uspmini {
enum class Alert : uint8_t { Unknown, Clear, Active, StaleActive };
class AlertState {
 public:
  static constexpr uint32_t kFreshMs = 30000;
  void accept(bool active, uint32_t now,uint8_t threats=0) {
    seen_ = true;
    expired_ = false;
    active_ = active;
    threats_=active?threats:0;
    at_ = now;
  }
  Alert state(uint32_t now, bool online=true) const {
    if (!seen_) return Alert::Unknown;
    if (!online || uint32_t(now-at_)>=kFreshMs) expired_=true;
    if (expired_) return active_ ? Alert::StaleActive : Alert::Unknown;
    return active_ ? Alert::Active : Alert::Clear;
  }
  uint8_t threats() const { return threats_; }
 private:
  uint8_t threats_=0;
  bool seen_ = false;
  mutable bool expired_=false;
  bool active_ = false;
  uint32_t at_ = 0;
};
}
