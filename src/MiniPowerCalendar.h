#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <time.h>
namespace uspmini {
struct Civil { int y,m,d; };
inline bool leap(int y){return y%4==0&&(y%100!=0||y%400==0);}
inline int monthDays(int y,int m) {
  if(m<1||m>12)return 0;
  if(m==2)return 28+leap(y);
  return 30+((m+(m>=8))&1);
}
inline bool validCivil(Civil c) {
  return c.y>=2020&&c.y<=2099&&c.d>=1&&c.d<=monthDays(c.y,c.m);
}
inline uint32_t dateId(Civil c){return c.y*10000u+c.m*100u+c.d;}
inline Civil nextDay(Civil c) {
  if(++c.d>monthDays(c.y,c.m)){c.d=1;if(++c.m>12){c.m=1;++c.y;}}
  return c;
}
// Include the UTC spillover of supported 2020..2099 local timestamps.
// The wider internal range covers 1970..2101, including the non-leap 2100.
inline bool calendarEpoch(int64_t utc){
  return utc>=0&&utc<4165516800LL;
}
inline int yearStartDay(int y){
  return 365*(y-1970)+(y-1969)/4-(y>2100?1:0);
}
inline int64_t dayIndex(Civil c) {
  if(c.y<1970||c.y>2101||c.d<1||c.d>monthDays(c.y,c.m))return -1;
  const int offset=c.m<=2?31*(c.m-1):59+(153*(c.m-3)+2)/5+leap(c.y);
  return yearStartDay(c.y)+offset+c.d-1;
}
inline Civil civilAt(int64_t seconds) {
  if(!calendarEpoch(seconds))return {};
  // calendarEpoch() guarantees a nonnegative value below UINT32_MAX.
  int days=int(uint32_t(seconds)/86400u);
  // At most one year low throughout the supported range.
  Civil c{1970+days/366,1,1};
  if(days>=yearStartDay(c.y+1))++c.y;
  days-=yearStartDay(c.y);
  while(days>=monthDays(c.y,c.m)){days-=monthDays(c.y,c.m);++c.m;}
  c.d=days+1;return c;
}
inline int lastSunday(int y,int m) {
  const int last=monthDays(y,m);
  const auto index=dayIndex({y,m,last});
  return index<0?0:last-int((index+4)%7);
}
inline int kyivOffset(int64_t utc) {
  const auto c=civilAt(utc);
  if(!c.y)return 0;
  if(c.m<3||c.m>10)return 120;
  if(c.m>3&&c.m<10)return 180;
  const auto transition=dayIndex({c.y,c.m,lastSunday(c.y,c.m)})*86400+3600;
  return c.m==3?(utc>=transition?180:120):(utc<transition?180:120);
}
inline Civil kyivDay(int64_t utc){
  if(!calendarEpoch(utc))return {};
  return civilAt(utc+kyivOffset(utc)*60);
}
inline bool transitionDay(Civil d) {
  return (d.m==3||d.m==10)&&d.d==lastSunday(d.y,d.m);
}
struct Stamp { Civil date{}; int minute=0,second=0,offset=0; int64_t epoch=0; bool fractional=false; uint32_t nanos=0; };
inline bool digits(const char*& p,int count,int& value) {
  value=0;
  for(int i=0;i<count;++i){if(*p<'0'||*p>'9')return false;value=value*10+*p++-'0';}
  return true;
}
inline bool sep(const char*& p,char expected){if(*p!=expected)return false;++p;return true;}
inline bool parseStamp(const char* p,const char* end,Stamp& out) {
  // Fixed 19-byte date/time plus at least one zone byte.
  if(end-p<20)return false;
  Stamp s;int hour,min,oh=0,om=0;
  if(!digits(p,4,s.date.y)||!sep(p,'-')||!digits(p,2,s.date.m)||
     !sep(p,'-')||!digits(p,2,s.date.d)||!sep(p,'T')||
     !digits(p,2,hour)||!sep(p,':')||!digits(p,2,min)||
     !sep(p,':')||!digits(p,2,s.second)||!validCivil(s.date)||
     hour>23||min>59||s.second>59)return false;
  if(*p=='.'){
    ++p;unsigned n=0;
    while(p<end&&*p>='0'&&*p<='9'){
      if(++n>9)return false;
      s.nanos=s.nanos*10+uint32_t(*p++-'0');
    }
    if(!n)return false;
    while(n++<9)s.nanos*=10;
    s.fractional=s.nanos!=0;
  }
  if(p==end)return false;
  if(*p=='Z')++p;
  else {
    if(end-p!=6||(*p!='+'&&*p!='-'))return false;
    const int sign=*p++=='+'?1:-1;
    if(!digits(p,2,oh)||!sep(p,':')||!digits(p,2,om)||oh>14||om>59||
       (oh==14&&om))return false;
    s.offset=sign*(oh*60+om);
  }
  if(p!=end)return false;
  s.minute=hour*60+min;
  s.epoch=dayIndex(s.date)*86400+int64_t(s.minute-s.offset)*60+s.second;
  out=s;return true;
}
inline bool parseStamp(const char* p,Stamp& out) {
  return p&&parseStamp(p,p+strlen(p),out);
}
/** The date and time of `local` counted in seconds, as if it were UTC. */
inline int64_t localSeconds(const struct tm& local) {
  return dayIndex({local.tm_year + 1900, local.tm_mon + 1, local.tm_mday}) * 86400 +
         local.tm_hour * 3600L + local.tm_min * 60 + local.tm_sec;
}

/**
 * The time of a minute of a day by the panel's clock; `day` may be past the
 * end of the month. In place of mktime(), whose tables take RAM.
 */
inline time_t localTime(int year, int month, int day, int minute) {
  const int64_t wanted = (dayIndex({year, month, 1}) + day - 1) * 86400 + minute * 60L;
  time_t at = time_t(wanted);
  // Correct by what the panel's clock shows then. The second round is for
  // a change to or from summer time between the two moments.
  for (int round = 0; round < 2; ++round) {
    struct tm local;
    localtime_r(&at, &local);
    at += time_t(wanted - localSeconds(local));
  }
  return at;
}
inline bool recent(int64_t stamp,int64_t now,int64_t maxAge) {
  if(maxAge<0)return false;
  // Unsigned subtraction after ordering is the exact nonnegative distance,
  // including opposite signed extremes. No signed addition or subtraction.
  if(stamp>now)return uint64_t(stamp)-uint64_t(now)<=5u;
  return uint64_t(now)-uint64_t(stamp)<=uint64_t(maxAge);
}
}
