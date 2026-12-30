// Host coverage for scheduling the two-stage power download.
#include "MiniPowerPoll.h"
#include "MiniSourceFails.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace uspmini;

static void checkBackoff(int status,uint32_t delay) {
  PowerPoll poll;
  unsigned checks=0;
  auto ready=[&](){++checks;return true;};
  const uint32_t start=UINT32_MAX-100;
  assert(poll.nextIf(start,ready)==PowerRequest::Summary);
  assert(poll.nextIf(start,ready)==PowerRequest::None);
  assert(poll.finish(PowerRequest::Summary,start,false,status));
  for(uint32_t ms=0;ms<delay;++ms)
    assert(poll.nextIf(start+ms,ready)==PowerRequest::None);
  assert(checks==1);
  assert(poll.nextIf(start+delay,ready)==PowerRequest::Summary);
  assert(checks==2);
}

static void checkBlockedGroup() {
  PowerPoll poll;
  const uint32_t start=UINT32_MAX-5000;
  assert(poll.next(start,true,true,false)==PowerRequest::Summary);
  assert(poll.finish(PowerRequest::Summary,start,true,200));
  unsigned checks=0;
  auto blocked=[&](){++checks;return false;};
  assert(poll.nextIf(start+1999,blocked)==PowerRequest::None);
  assert(checks==0);
  assert(poll.nextIf(start+2000,blocked)==PowerRequest::None);
  assert(poll.groupNext()&&checks==1);
  assert(poll.nextIf(start+15000,blocked)==PowerRequest::None);
  assert(!poll.groupNext()&&checks==1);
  assert(poll.next(start+74999,true,true,false)==PowerRequest::None);
  assert(poll.next(start+75000,true,true,false)==PowerRequest::Summary);
}

static void checkRefresh() {
  PowerPoll poll;
  assert(poll.next(0,false,true,false)==PowerRequest::None);
  assert(poll.next(0,true,true,true)==PowerRequest::None);
  assert(poll.next(0,true,false,false)==PowerRequest::None);
  assert(poll.next(0,true,true,false)==PowerRequest::Summary);
  assert(poll.finish(PowerRequest::Summary,100,true,200));
  assert(poll.next(2100,true,true,false)==PowerRequest::Group);
  assert(poll.finish(PowerRequest::Group,3000,true,200));
  unsigned checks=0;
  auto ready=[&](){++checks;return true;};
  for(uint32_t now=3000;now<903000;++now)
    assert(poll.nextIf(now,ready)==PowerRequest::None);
  assert(checks==0);
  assert(poll.nextIf(903000,ready)==PowerRequest::Summary);
  assert(checks==1);
}

// A source that stays silent is given a longer pause, never a shorter one,
// and a good answer is not held back by it.
static void checkLongerPause() {
  PowerPoll poll;
  assert(poll.next(0,true,true,false)==PowerRequest::Summary);
  assert(poll.finish(PowerRequest::Summary,0,false,-1,600000));
  assert(poll.next(599999,true,true,false)==PowerRequest::None);
  assert(poll.next(600000,true,true,false)==PowerRequest::Summary);
  assert(poll.finish(PowerRequest::Summary,600000,false,429,300000));
  assert(poll.next(1199999,true,true,false)==PowerRequest::None);
  assert(poll.next(1200000,true,true,false)==PowerRequest::Summary);
  assert(poll.finish(PowerRequest::Summary,1200000,true,200,600000));
  assert(poll.next(1202000,true,true,false)==PowerRequest::Group);
}

// Ends the request that is due now; the answer comes at once.
static void answer(PowerPoll& poll,uint32_t now,PowerRequest due,bool valid,bool more=false) {
  assert(poll.next(now-1,true,true,false)==PowerRequest::None);
  assert(poll.next(now,true,true,false)==due);
  if(poll.backupNext())assert(poll.finishBackup(due,now,valid,more,false));
  else assert(poll.finish(due,now,valid,valid?200:-1));
}

// The main source fails: the backup source is asked, then the main one again.
static void checkBackup(uint32_t start) {
  PowerPoll poll;
  poll.reset(start);
  poll.setBackup(true);
  assert(poll.next(start,true,true,false)==PowerRequest::Summary);
  assert(poll.finish(PowerRequest::Summary,start,false,-1));
  assert(poll.backupNext()&&!poll.groupNext());
  answer(poll,start+2000,PowerRequest::BackupNote,true);
  answer(poll,start+4000,PowerRequest::BackupPlan,true,true);
  answer(poll,start+6000,PowerRequest::BackupTomorrow,true);
  assert(!poll.backupNext());
  // The main source is asked every 5 minutes, the backup every 15.
  answer(poll,start+306000,PowerRequest::Summary,false);
  answer(poll,start+606000,PowerRequest::Summary,false);
  answer(poll,start+906000,PowerRequest::Summary,false);
  answer(poll,start+908000,PowerRequest::BackupNote,true);
  answer(poll,start+910000,PowerRequest::BackupPlan,true);   // without tomorrow
  answer(poll,start+1210000,PowerRequest::Summary,true);
  answer(poll,start+1212000,PowerRequest::Group,true);
  // Back to normal. The next failure asks the backup at once again.
  answer(poll,start+2112000,PowerRequest::Summary,false);
  answer(poll,start+2114000,PowerRequest::BackupNote,false);
  answer(poll,start+2414000,PowerRequest::Summary,true);
  answer(poll,start+2416000,PowerRequest::Group,false);
  assert(poll.backupNext());
}

// Ends a good group request whose answer has no plan for today.
static void answerNoPlan(PowerPoll& poll,uint32_t now) {
  answer(poll,now,PowerRequest::Summary,true);
  assert(poll.next(now+2000,true,true,false)==PowerRequest::Group);
  assert(poll.finish(PowerRequest::Group,now+2000,true,200,0,true));
}

// The main source answers well but has no plan for today: the backup source
// is asked after each such answer, and the main one every 15 minutes.
static void checkNoPlan(uint32_t before) {
  const uint32_t start=before+300000;
  PowerPoll poll,alone;   // `alone`: the backup source has no such operator
  for(PowerPoll* p:{&poll,&alone}){
    p->reset(before);
    assert(p->next(before,true,true,false)==PowerRequest::Summary);
    assert(p->finish(PowerRequest::Summary,before,false,-1));
  }
  poll.setBackup(true);
  answerNoPlan(poll,start);
  answer(poll,start+4000,PowerRequest::BackupNote,true);
  answer(poll,start+6000,PowerRequest::BackupPlan,true);
  answerNoPlan(poll,start+906000);
  answer(poll,start+910000,PowerRequest::BackupNote,true);
  answer(poll,start+912000,PowerRequest::BackupPlan,false);   // no plan there either
  // The main source fails and comes back sooner than the backup is due.
  answer(poll,start+1812000,PowerRequest::Summary,false);
  answer(poll,start+1814000,PowerRequest::BackupNote,true);
  answer(poll,start+1816000,PowerRequest::BackupPlan,true);
  answerNoPlan(poll,start+2116000);
  assert(!poll.backupNext());
  // With a plan for today the backup is not asked.
  answer(poll,start+3018000,PowerRequest::Summary,true);
  answer(poll,start+3020000,PowerRequest::Group,true);
  assert(!poll.backupNext());

  answerNoPlan(alone,start);
  assert(!alone.backupNext());
}

// Ends a request for a part that came from another version of the file.
static void answerChanged(PowerPoll& poll,uint32_t now,PowerRequest due) {
  assert(poll.next(now-1,true,true,false)==PowerRequest::None);
  assert(poll.next(now,true,true,false)==due);
  assert(poll.finishBackup(due,now,false,false,true));
}

// The backup file changes between its parts: they are read again from the
// first one, but only once. Then the main source has its turn as usual.
static void checkBackupChanged(PowerRequest second) {
  const bool tomorrow=second==PowerRequest::BackupTomorrow;
  PowerPoll poll;
  poll.reset(0);
  poll.setBackup(true);
  assert(poll.next(0,true,true,false)==PowerRequest::Summary);
  assert(poll.finish(PowerRequest::Summary,0,false,-1));
  uint32_t now=2000;
  for(int round=0;round<2;++round){
    answer(poll,now,PowerRequest::BackupNote,true);
    if(tomorrow)answer(poll,now+=2000,PowerRequest::BackupPlan,true,true);
    answerChanged(poll,now+=2000,second);
    assert(poll.backupNext()==(round==0));
    now+=2000;
  }
  now+=298000;
  answer(poll,now,PowerRequest::Summary,false);
  // The next time the parts may be read again once more. A plan for today
  // that came in the meantime is good for 15 minutes.
  assert(poll.backupNext()==!tomorrow);
  if(tomorrow)return;
  answer(poll,now+2000,PowerRequest::BackupNote,true);
  answerChanged(poll,now+4000,second);
  answer(poll,now+6000,PowerRequest::BackupNote,true);
  answer(poll,now+8000,PowerRequest::BackupPlan,true);
  assert(!poll.backupNext());
}

// SvitloPulse stays silent for a day and is asked less and less often
// (MiniSourceFails.h). The backup plan must not get old (45 minutes) because
// of that, also when every second request to the backup source fails.
static void checkBackupInLongOutage(bool shaky) {
  PowerPoll poll;
  SourceFails fails;
  poll.setBackup(true);
  uint32_t goodAt=0;
  bool good=true;
  for(uint32_t now=0;now<86400000;now+=1000){
    const auto request=poll.next(now,true,true,false);
    if(request==PowerRequest::Summary)
      assert(poll.finish(request,now,false,-1,powerFailPause(fails,request,false,-1)));
    if(request==PowerRequest::BackupNote){
      good=!shaky||!good;
      assert(poll.finishBackup(request,now,good,false,false));
      fails.note(Source::Backup,good);
    }
    if(request==PowerRequest::BackupPlan){
      assert(poll.finishBackup(request,now,true,false,false));
      goodAt=now;
    }
    assert(now-goodAt<45*60000);
  }
  assert(fails.pauseMinutes(Source::Power)==10);
}

// A request ends only with the method of its own source.
static void checkWrongFinish() {
  PowerPoll poll;
  poll.setBackup(true);
  assert(poll.next(0,true,true,false)==PowerRequest::Summary);
  assert(!poll.finishBackup(PowerRequest::Summary,0,true,false,false));
  assert(poll.finish(PowerRequest::Summary,0,false,-1));
  assert(poll.next(2000,true,true,false)==PowerRequest::BackupNote);
  assert(!poll.finish(PowerRequest::BackupNote,2000,true,200));
  assert(poll.finishBackup(PowerRequest::BackupNote,2000,true,false,false));
}

// The long pause a server asked for stays, also when the backup finds no
// free time for a minute.
static void checkBackupBlocked() {
  PowerPoll poll;
  poll.setBackup(true);
  assert(poll.next(0,true,true,false)==PowerRequest::Summary);
  assert(poll.finish(PowerRequest::Summary,0,false,429));
  assert(poll.next(59999,true,false,false)==PowerRequest::None);
  assert(poll.backupNext());
  assert(poll.next(60000,true,false,false)==PowerRequest::None);
  assert(!poll.backupNext());
  assert(poll.next(659999,true,true,false)==PowerRequest::None);
  assert(poll.next(660000,true,true,false)==PowerRequest::Summary);
}

int main() {
  checkBackoff(-1,300000);
  checkBackoff(403,600000);
  checkBackoff(429,600000);
  checkBlockedGroup();
  checkRefresh();
  checkLongerPause();
  checkBackup(0);
  checkBackup(UINT32_MAX-5000);
  checkNoPlan(0);
  checkNoPlan(UINT32_MAX-5000);
  checkBackupChanged(PowerRequest::BackupPlan);
  checkBackupChanged(PowerRequest::BackupTomorrow);
  checkBackupBlocked();
  checkBackupInLongOutage(false);
  checkBackupInLongOutage(true);
  checkWrongFinish();
  std::puts("PASS: power readiness, group expiry, cooldowns, backup and rollover");
}
