#pragma once
#include <stdint.h>
namespace uspmini {
enum class PowerRequest : uint8_t { None, Summary, Group };
// The usual pause after a failed request with the HTTP code `http`: 5 minutes
// (10 when the server asks to slow down), so a slow or broken server cannot
// keep the panel busy.
constexpr uint32_t powerRetryDelay(int http){return http==403||http==429?600000:300000;}
// Policy only: never start a concurrent HTTPS session. Caller owns network
// readiness, higher-priority alerts/weather and the actual TLS client.
class PowerPoll {
 public:
  void reset(uint32_t now){
    at_=now;delay_=0;phase_=PowerRequest::Summary;enabled_=false;running_=false;
  }
  PowerRequest next(uint32_t now,bool enabled,bool networkReady,bool higherDue){
    if(!enabled){reset(now);return PowerRequest::None;}
    return nextIf(now,[=](){return networkReady&&!higherDue;});
  }
  // Expire a pending group even when resources are unavailable. Inspect
  // the heap and alert state only when a request could actually start.
  template<class Ready>
  PowerRequest nextIf(uint32_t now,Ready ready){
    if(!enabled_){reset(now);enabled_=true;}
    if(running_)return PowerRequest::None;
    if(phase_==PowerRequest::Group&&uint32_t(now-at_)>=15000){
      phase_=PowerRequest::Summary;at_=now;delay_=60000;
    }
    if(uint32_t(now-at_)<delay_||!ready())return PowerRequest::None;
    running_=true;return phase_;
  }
  /** True when the group request is the next one (after a good summary). */
  bool groupNext() const { return enabled_&&phase_==PowerRequest::Group; }
  /**
   * Note the end of a request and choose the next one.
   *
   * @param failPause a longer pause after a failure than powerRetryDelay(),
   *                  for a server that stays silent (MiniSourceFails.h).
   */
  bool finish(PowerRequest request,uint32_t now,bool valid,int http,uint32_t failPause=0){
    if(!enabled_||!running_||request!=phase_)return false;
    running_=false;at_=now;
    if(valid&&http==200&&request==PowerRequest::Summary){
      phase_=PowerRequest::Group;delay_=2000;return true;
    }
    phase_=PowerRequest::Summary;
    const uint32_t retry=powerRetryDelay(http);
    delay_=valid&&http==200?900000:failPause>retry?failPause:retry;
    return true;
  }
 private:
  uint32_t at_=0,delay_=0;
  PowerRequest phase_=PowerRequest::Summary;
  bool enabled_=false,running_=false;
};
}
