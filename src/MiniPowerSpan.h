#pragma once
#include "MiniPowerSnapshot.h"
#include "MiniPowerIds.h"
#include "MiniPowerJsonGuard.h"
#include <string.h>
#include <stdio.h>
#include "MiniFlashText.h"   // USP_SNPRINTF(): format texts stay in flash
#include <memory>
#include <new>
namespace uspmini {
// A view over a fully grammar-validated response. No owned JSON strings.
struct PowerSpan {
  const char* p=nullptr;const char* end=nullptr;
  PowerSpan()=default;
  PowerSpan(const char* first,const char* last):p(first),end(last){}
  explicit operator bool()const{return p&&end&&p<end;}
};
inline void spanWs(const char*& p,const char* end) {
  while(p<end&&(*p==' '||*p=='\t'||*p=='\r'||*p=='\n'))++p;
}
inline const char* spanStringEnd(const char* p,const char* end) {
  if(p==end||*p++!='"')return nullptr;
  while(p<end){
    const char c=*p++;
    if(c=='"')return p;
    if(c=='\\'){if(p==end)return nullptr;++p;}
  }
  return nullptr;
}
inline const char* spanValueEnd(const char* p,const char* end) {
  if(p==end)return nullptr;
  if(*p=='"')return spanStringEnd(p,end);
  if(*p=='{'||*p=='['){
    unsigned depth=0;
    do {
      if(*p=='"'){p=spanStringEnd(p,end);if(!p)return nullptr;continue;}
      if(*p=='{'||*p=='[')++depth;
      else if(*p=='}'||*p==']')--depth;
      ++p;
    }while(p<end&&depth);
    return depth?nullptr:p;
  }
  while(p<end&&*p!=','&&*p!=']'&&*p!='}'&&*p!=' '&&*p!='\t'&&*p!='\r'&&*p!='\n')++p;
  return p;
}
inline bool spanEqual(PowerSpan s,const char* value,bool quoted=true) {
  if(!s||!value)return false;
  const size_t n=strlen(value);
  if(quoted)return size_t(s.end-s.p)==n+2&&*s.p=='"'&&s.end[-1]=='"'&&!memcmp(s.p+1,value,n);
  return size_t(s.end-s.p)==n&&!memcmp(s.p,value,n);
}
inline PowerSpan spanField(PowerSpan object,const char* key) {
  if(!object||*object.p!='{')return {};
  const char* p=object.p+1;
  while(p<object.end){
    spanWs(p,object.end);
    if(p==object.end||*p=='}')return {};
    const char* keyStart=p;const char* keyEnd=spanStringEnd(p,object.end);
    if(!keyEnd)return {};
    p=keyEnd;spanWs(p,object.end);
    if(p==object.end||*p++!=':')return {};
    spanWs(p,object.end);
    const char* e=spanValueEnd(p,object.end);
    if(!e||e==p)return {};
    if(spanEqual({keyStart,keyEnd},key))return {p,e};
    p=e;spanWs(p,object.end);
    if(p==object.end||*p++!=',')return {};
  }
  return {};
}
inline bool spanU32(PowerSpan s,uint32_t& value) {
  if(!s)return false;
  uint32_t n=0;
  for(auto p=s.p;p<s.end;++p){
    if(*p<'0'||*p>'9'||n>(UINT32_MAX-uint32_t(*p-'0'))/10)return false;
    n=n*10+uint32_t(*p-'0');
  }
  value=n;return true;
}
inline bool spanStamp(PowerSpan s,Stamp& out) {
  char value[40];
  if(!s||*s.p!='"'||s.end[-1]!='"'||s.end-s.p<3||size_t(s.end-s.p-2)>=sizeof(value))return false;
  const size_t n=s.end-s.p-2;
  for(size_t i=0;i<n;++i)if(s.p[i+1]=='\\'||uint8_t(s.p[i+1])>=127)return false;
  memcpy(value,s.p+1,n);value[n]=0;return parseStamp(value,out);
}
inline bool spanBool(PowerSpan s,bool& value) {
  if(spanEqual(s,"true",false)){value=true;return true;}
  if(spanEqual(s,"false",false)){value=false;return true;}
  return false;
}
inline PowerSpan validatedPowerSpan(const char* data,size_t size) {
  std::unique_ptr<PowerJsonGuard> guard(new(std::nothrow) PowerJsonGuard);
  if(!guard||!guard->check(data,size))return {};
  const char* p=data;spanWs(p,data+size);
  const char* e=spanValueEnd(p,data+size);return {p,e};
}
struct SpanScratch {
  // Metadata and intervals are parsed sequentially. Reuse timestamp scratch.
  Stamp start,end;
  PowerSnapshot snapshot;
  char key[54]{};
};
inline bool spanInterval(PowerSpan obj,Civil day,PowerInterval& out,SpanScratch& w) {
  auto& a=w.start;auto& b=w.end;
  if(!spanStamp(spanField(obj,"start"),a)||!spanStamp(spanField(obj,"end"),b)||
     a.second||b.second||a.fractional||b.fractional||
     a.offset!=kyivOffset(a.epoch)||b.offset!=kyivOffset(b.epoch)||
     dateId(a.date)!=dateId(day)||a.epoch>=b.epoch)return false;
  const auto endDate=dateId(b.date);
  if(endDate!=dateId(day)&&(endDate!=dateId(nextDay(day))||b.minute!=0))return false;
  const auto k=spanField(obj,"kind");PowerSlot kind;
  if(spanEqual(k,"off"))kind=PowerSlot::Off;
  else if(spanEqual(k,"maybe"))kind=PowerSlot::Possible;
  else if(spanEqual(k,"on"))kind=PowerSlot::NotPlanned;
  else return false;
  out={uint16_t(a.minute),uint16_t(endDate==dateId(day)?b.minute:1440),kind};
  return true;
}
inline bool spanDay(PowerSpan arr,Civil date,PowerDay& day,SpanScratch& w) {
  if(!arr||*arr.p!='[')return false;
  day.date=dateId(date);const char* p=arr.p+1;unsigned count=0;
  const bool transition=transitionDay(date);
  while(p<arr.end){
    spanWs(p,arr.end);
    if(p==arr.end)return false;
    if(*p==']')return validDay(day);
    const char* e=spanValueEnd(p,arr.end);
    if(!e||e==p||++count>8)return false;
    if(!transition){
      if(!spanInterval({p,e},date,day.slots[day.count],w))return false;
      ++day.count;
    }
    p=e;spanWs(p,arr.end);
    if(p==arr.end)return false;
    if(*p==']')return validDay(day);
    if(*p++!=',')return false;
  }
  return false;
}
inline __attribute__((noinline)) bool spanMetadata(PowerSpan root,const char* op,const char* group,
    int64_t now,const PowerSummary& summary,SpanScratch& w) {
  auto& s=w.snapshot;auto& at=w.start;auto& updated=w.end;bool stale;
  auto g=spanField(root,"group"),o=spanField(root,"operator");
  USP_SNPRINTF(w.key,sizeof(w.key),"%s:%s",op,group);
  if(!spanU32(spanField(root,"rev"),s.rev)||!spanStamp(spanField(root,"at"),at)||
     !spanEqual(spanField(g,"key"),w.key)||!spanEqual(spanField(g,"group"),group)||
     !spanEqual(spanField(g,"operator_id"),op)||!spanEqual(spanField(o,"id"),op)||
     !spanBool(spanField(o,"stale"),stale)||!spanStamp(spanField(o,"updated_at"),updated))return false;
  auto plan=spanField(g,"plan_status"),cls=spanField(g,"class");
  if(!plan||*plan.p!='"'||!cls||*cls.p!='"')return false;
  if(dateId(kyivDay(at.epoch))!=dateId(kyivDay(now)))return false;
  s.snapshotAt=at.epoch;s.snapshotNanos=at.nanos;s.operatorAt=updated.epoch;
  s.fresh=!stale&&recent(at.epoch,now,120)&&recent(updated.epoch,now,2700)&&updated.epoch<=at.epoch+5;
  // The server publishes a new snapshot about every 30 s, and the group is
  // read a few seconds after the summary. Accept the same snapshot or one of
  // the next two, published at most 90 s after the summary.
  const bool sameSnapshot=summary.rev==s.rev&&summary.at==at.epoch&&summary.nanos==at.nanos;
  const bool nextSnapshot=s.rev>summary.rev&&s.rev-summary.rev<=2&&
      at.epoch>=summary.at&&at.epoch-summary.at<=90;
  s.matchingSummary=summary.real&&recent(summary.at,now,120)&&(sameSnapshot||nextSnapshot);
  s.reportedPlan=s.fresh&&s.matchingSummary&&spanEqual(plan,"applies")&&(spanEqual(cls,"planned")||spanEqual(cls,"on"));
  // Emergency outages replace the plan. "restore_at" is sent only while the
  // power is off; w.start is free here (the intervals are read later).
  s.emergency=s.fresh&&s.matchingSummary&&spanEqual(cls,"emergency");
  s.restoreAt=spanStamp(spanField(g,"restore_at"),w.start)?w.start.epoch:0;
  return true;
}
inline bool spanGroup(const char* data,size_t size,const char* op,const char* group,
    int64_t now,const PowerSummary& summary,PowerSnapshot& out,
    bool requireFreshMatch=false) {
  if(!safeId(op,false)||!safeId(group,true)||now<1577836800LL||now>=4102444800LL)return false;
  auto root=validatedPowerSpan(data,size);if(!root)return false;
  std::unique_ptr<SpanScratch> w(new(std::nothrow) SpanScratch);
  if(!w||!spanMetadata(root,op,group,now,summary,*w))return false;
  const Civil day=kyivDay(now);auto g=spanField(root,"group");
  if(!spanDay(spanField(g,"today"),day,w->snapshot.today,*w)||
     !spanDay(spanField(g,"tomorrow"),nextDay(day),w->snapshot.tomorrow,*w))return false;
  if(requireFreshMatch&&(!w->snapshot.fresh||!w->snapshot.matchingSummary))return false;
  out=w->snapshot;return true;
}
}

