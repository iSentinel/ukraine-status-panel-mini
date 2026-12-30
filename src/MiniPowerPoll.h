#pragma once
#include <stdint.h>
namespace uspmini {
// The last three are the parts of the backup source (MiniPowerBackup.h),
// asked in this order.
enum class PowerRequest : uint8_t { None, Summary, Group, BackupNote, BackupPlan, BackupTomorrow };
// While the main source fails or has no plan for today, the backup source is asked again only this
// long after its last good answer.
constexpr uint32_t kBackupRefreshMs=900000;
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
    // A backup request that finds no free time gives way to the main source.
    if(backupNext()&&uint32_t(now-at_)>=60000){
      phase_=PowerRequest::Summary;at_=now;delay_=retry_;
    }
    if(uint32_t(now-at_)<delay_||!ready())return PowerRequest::None;
    running_=true;return phase_;
  }
  /** True when the group request is the next one (after a good summary). */
  bool groupNext() const { return enabled_&&phase_==PowerRequest::Group; }
  /** Say whether the backup source knows the chosen operator. */
  void setBackup(bool known){backup_=known;backupGood_=false;}
  /** True when the next request goes to the backup source. */
  bool backupNext() const {
    return phase_>=PowerRequest::BackupNote;
  }
  /**
   * Note the end of a request to the main source and choose the next one.
   *
   * @param http      HTTP code of the answer.
   * @param failPause a longer pause after a failure than powerRetryDelay(),
   *                  for a server that stays silent (MiniSourceFails.h).
   * @param noPlan    a good answer has no plan for today: the backup source
   *                  is asked for it, and the main one again as usual.
   */
  bool finish(PowerRequest request,uint32_t now,bool valid,int http,uint32_t failPause=0,
              bool noPlan=false){
    if(backupNext()||!ended(request,now))return false;
    if(valid&&http==200&&request==PowerRequest::Summary){
      phase_=PowerRequest::Group;delay_=2000;return true;
    }
    phase_=PowerRequest::Summary;
    const uint32_t retry=powerRetryDelay(http);
    delay_=valid&&http==200?900000:failPause>retry?failPause:retry;
    if(valid&&http==200&&!noPlan)backupGood_=false;   // the next failure asks at once
    else if(backup_&&(!backupGood_||uint32_t(now-backupAt_)>=kBackupRefreshMs)){
      retry_=delay_;phase_=PowerRequest::BackupNote;delay_=2000;restarted_=false;
    }
    return true;
  }
  /**
   * Note the end of a request to the backup source and choose the next one.
   *
   * Each part follows a good one before it. After the last one, and after
   * any failure, the main source is asked again when its own pause is over.
   * Only when the file has changed in between, the parts are read again from
   * the first one, once: the file changes about every 5 minutes.
   *
   * @param more     a good BackupPlan left tomorrow for one more request.
   * @param changed  the part was refused: the file has changed since its
   *                 first part.
   */
  bool finishBackup(PowerRequest request,uint32_t now,bool valid,bool more,bool changed){
    if(!backupNext()||!ended(request,now))return false;
    if(valid&&request!=PowerRequest::BackupNote){backupGood_=true;backupAt_=now;}
    if(changed&&!restarted_){
      restarted_=true;phase_=PowerRequest::BackupNote;delay_=2000;return true;
    }
    const bool next=valid&&(request==PowerRequest::BackupNote||
                            (request==PowerRequest::BackupPlan&&more));
    phase_=next?PowerRequest(uint8_t(request)+1):PowerRequest::Summary;
    delay_=next?2000:retry_;
    return true;
  }
 private:
  // The running request has ended. False when it was not this one.
  bool ended(PowerRequest request,uint32_t now){
    if(!enabled_||!running_||request!=phase_)return false;
    running_=false;at_=now;return true;
  }
  uint32_t at_=0,delay_=0,retry_=0,backupAt_=0;
  PowerRequest phase_=PowerRequest::Summary;
  bool enabled_=false,running_=false,backup_=false,backupGood_=false;
  bool restarted_=false;   // the parts of the backup file are read again
};
}
