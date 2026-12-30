#pragma once
// Ballistic missiles during an alert in Kyiv, from the public report of
// alerts.in.ua (docs/ALERT_SOURCES.md).
//
// Kyiv Digital says when an alert starts and ends, but it often names only
// "missile". The report has a list of threats with their places:
//   ## 4. THREAT ACTIVITY
//   - **21:22 — ballistic missiles** over m. Kyiv (м. Київ), ... — a message
// A line of an earlier day has a date: "- **Dec 27, 23:55 — ...".
// Such a line adds "ballistic" to the causes of the alert. The report never
// starts, ends or delays an alert, and a failed request changes nothing.
//
// Only plain C++ here: tests/test_ballistic_report.cpp.
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "MiniPowerCalendar.h"   // Civil, digits()
#include "MiniTextFinder.h"
#ifndef PSTR
#define PSTR(s) (s)   // on a computer (the host tests)
#endif

namespace uspmini {
// Room for "Last-Modified": "Mon, 28 Dec 2026 19:39:04 GMT".
constexpr size_t kDateMarkSize=30;
// A line this much older than the alert still belongs to it: the message of
// the Air Force comes before the sirens.
constexpr int32_t kBallisticBeforeMin=10;
// A time without a date that is this much later than the report is from the
// day before: the two are written at slightly different moments.
constexpr int32_t kReportSlackMin=5;

/** Read "21:22" as the minute of the day and move `p` behind it. */
inline bool readClock(const char*& p,int& minute) {
  int hour,min;
  if(!digits(p,2,hour)||!sep(p,':')||!digits(p,2,min)||hour>23||min>59)return false;
  minute=hour*60+min;
  return true;
}

/**
 * Minutes since 1970 of a local time such as "2026-12-28 21:23:47".
 *
 * Both times compared here (the alert and the report) are Kyiv time, so no
 * time zone is needed. Across a change to or from summer time the difference
 * is wrong by an hour.
 *
 * @param text    ended with a zero byte; what follows the minutes is not read
 * @param between the character between the date and the time
 * @return -1 when it is not such a time
 */
inline int32_t localMinutes(const char* text,char between) {
  Civil day;
  int minute;
  if(!digits(text,4,day.y)||!sep(text,'-')||!digits(text,2,day.m)||!sep(text,'-')||
     !digits(text,2,day.d)||!sep(text,between)||!readClock(text,minute)||!validCivil(day))
    return -1;
  return int32_t(dayIndex(day))*1440+minute;
}

/** Read an English month such as "Dec" and move `p` behind it; 0: none. */
inline int readMonth(const char*& p) {
  const char* const names=PSTR("JanFebMarAprMayJunJulAugSepOctNovDec");
  for(int month=0;month<12;++month) {
    int same=0;
    while(same<3&&p[same]==char(USP_TEXT_BYTE(names,month*3+same)))++same;
    if(same==3) { p+=3; return month+1; }
  }
  return 0;
}

/**
 * The time of a line, in minutes since 1970 (Kyiv time), or -1.
 *
 * @param text   "21:22" for the day of the report, or "Dec 27, 23:55"
 * @param report the time of the report itself, from localMinutes()
 */
inline int32_t lineMinutes(const char* text,int32_t report) {
  const Civil today=civilAt(int64_t(report)*60);
  Civil day=today;
  int minute;
  const int month=readMonth(text);
  if(month) {
    if(!sep(text,' ')||*text<'1'||*text>'9')return -1;
    day.m=month;
    day.d=*text++-'0';
    if(*text>='0'&&*text<='9')day.d=day.d*10+*text++-'0';
    if(!sep(text,',')||!sep(text,' '))return -1;
    if(dateId(day)>dateId(today))--day.y;   // December, read in January
  }
  if(!readClock(text,minute)||*text||!validCivil(day))return -1;
  const int32_t at=int32_t(dayIndex(day))*1440+minute;
  return !month&&at>report+kReportSlackMin?at-1440:at;
}

/**
 * Looks for ballistic missiles over Kyiv in the report, byte by byte.
 *
 * A line is taken apart at its separators, and only the part being read is
 * kept, because a line can name a hundred places. A line that differs from
 * the form at the top of this file is left out.
 */
class BallisticScan {
 public:
  static constexpr uint32_t kBytes=98304;   // the longest report accepted

  /** `start`: when the alert began, from localMinutes(). */
  explicit BallisticScan(int32_t start) : start_(start) {}

  /** Take the next byte. Always true: any text may stand in the report. */
  bool feed(char c) {
    if(report_<0) {
      readReportTime(c);
      return true;
    }
    if(c=='\n') {
      if(step_==Step::Time)readHeading();
      else if(step_==Step::Places)endPlace(0);
      begin(Step::Time);
    } else if(step_!=Step::Skip) {
      keep(c);
      readPart();
    }
    return true;
  }
  /** True when the answer is known: the rest may be left unread. */
  bool done() const { return found_||ended_; }
  /** True when the report names ballistic missiles over Kyiv. */
  bool found() const { return found_; }

 private:
  // The parts of a line: "- **21:22", "ballistic missiles", the places.
  enum class Step : uint8_t { Time, Kind, Places, Skip };

  void begin(Step step) {
    step_=step;
    length_=0;
    part_[0]=0;
    cut_=false;
  }
  // Of a part that is too long only its end is kept, for its separator.
  void keep(char c) {
    if(length_==kPart) {
      memmove(part_,part_+1,kPart-1);
      --length_;
      cut_=true;
    }
    part_[length_++]=c;
    part_[length_]=0;
  }
  bool startsWith(const char* text) const { return !cut_&&skipText(part_,text); }
  // The byte behind `text` when `from` begins with it, else nullptr.
  static const char* skipText(const char* from,const char* text) {
    for(;USP_TEXT_BYTE(text,0);++text,++from)
      if(*from!=char(USP_TEXT_BYTE(text,0)))return nullptr;
    return from;
  }
  bool endsWith(const char* text,size_t size) const {
    return length_>=size&&skipText(part_+length_-size,text);
  }

  // "LOCAL TIME ... (Europe/Kyiv, 2026-12-28T21:34:10+02:00)" at the top.
  void readReportTime(char c) {
    if(!zoneSeen_) {
      zoneSeen_=zone_.feed(c,PSTR("(Europe/Kyiv, "));
      return;
    }
    keep(c);
    if(length_<16)return;   // "2026-12-28T21:34"
    report_=localMinutes(part_,'T');
    zoneSeen_=false;        // not a time: look for the next one
    begin(report_<0?Step::Time:Step::Skip);
  }
  // The section of the threats begins at its heading and ends at the next.
  void readHeading() {
    if(inside_)ended_=ended_||startsWith(PSTR("## "));
    else inside_=startsWith(PSTR("## 4. THREAT ACTIVITY"))&&length_==21;
  }
  // Look whether the last byte ended a part of the line.
  void readPart() {
    switch(step_) {
      case Step::Time:
        if(endsWith(PSTR(" \u2014 "),5)) {
          readHeading();
          begin(inside_&&!ended_&&timeCounts()?Step::Kind:Step::Skip);
        } else if(length_==kPart) {
          readHeading();
          begin(Step::Skip);
        }
        break;
      case Step::Kind:
        if(endsWith(PSTR("** over "),8))begin(kindCounts()?Step::Places:Step::Skip);
        else if(length_==kPart)begin(Step::Skip);
        break;
      case Step::Places:
        if(endsWith(PSTR(", "),2))endPlace(2);
        else if(endsWith(PSTR(" and "),5))endPlace(5);
        else if(endsWith(PSTR(" \u2014 "),5)) {
          endPlace(5);         // a message for people follows
          begin(Step::Skip);
        }
        break;
      case Step::Skip:
        break;
    }
  }
  // "- **21:22 — ": does the line belong to this alert?
  bool timeCounts() {
    part_[length_-5]=0;
    return startsWith(PSTR("- **"))&&
           lineMinutes(part_+4,report_)>=start_-kBallisticBeforeMin;
  }
  // "ballistic missiles** over ", also with " in flight" or " (2 tracked)".
  bool kindCounts() {
    part_[length_-8]=0;
    const char* p=skipText(part_,PSTR("ballistic missiles"));
    if(!p)return false;
    if(const char* flying=skipText(p,PSTR(" in flight")))p=flying;
    if(const char* count=skipText(p,PSTR(" ("))) {
      p=count;
      while(*p>='0'&&*p<='9')++p;
      if(p==count||!(p=skipText(p,PSTR(" tracked)"))))return false;
    }
    return !*p;
  }
  // The name of a place is whole; `tail`: the length of its separator.
  void endPlace(size_t tail) {
    part_[length_-tail]=0;
    const char* const rest=cut_?nullptr:skipText(part_,PSTR("m. Kyiv (м. Київ)"));
    if(rest&&!*rest)found_=true;
    begin(Step::Places);
  }

  static constexpr size_t kPart=56;   // longer than the longest known kind
  int32_t start_,report_=-1;
  char part_[kPart+1]={};
  uint8_t length_=0;
  Step step_=Step::Time;
  bool cut_=false,zoneSeen_=false,inside_=false,ended_=false,found_=false;
  TextFinder zone_;
};

/** When the report is asked for during one alert, and what it has said. */
class BallisticWatch {
 public:
  static constexpr uint8_t kPollSec=30;
  static constexpr uint8_t kRetrySec=60;      // after a failed request
  static constexpr uint8_t kRefusedSec=120;   // after an answer 403 or 429

  // Without a constructor of its own the compiler keeps a ready copy of the
  // values below in RAM.
  BallisticWatch() {}
  /** Forget everything: the alert is over, or the place has changed. Only
   *  the pause that the server asked for (403 or 429) goes on. */
  void forget() {
    const uint32_t at=at_;
    const bool refused=pauseSec_==kRefusedSec;
    *this=BallisticWatch{};
    if(refused){at_=at;pauseSec_=kRefusedSec;}
  }

  /**
   * Called after each good answer of Kyiv Digital.
   *
   * @param active there is an alert now
   * @param since  when it began, "2026-12-28 21:23:47" in Kyiv time. The
   *               first time of an alert that can be read is kept.
   * @param number how many alerts Kyiv has had, this one included; -1 when
   *               the answer does not say. Another number is another alert:
   *               the all-clear between the two was missed, for example
   *               without a network. In all answers seen the number grew
   *               only at the start of an alert (docs/ALERT_SOURCES.md), so a
   *               pause in the answers alone forgets nothing.
   */
  void follow(bool active,const char* since,int32_t number) {
    if(!active||(number>=0&&number_>=0&&number!=number_))forget();
    if(!active)return;
    if(number_<0)number_=number;
    if(start_<0&&since)start_=localMinutes(since,' ');
  }
  /** True when the report should be read (again). */
  bool due(uint32_t now) const {
    return start_>=0&&!found_&&(!pauseSec_||uint32_t(now-at_)>=pauseSec_*1000u);
  }
  /**
   * Note the end of a request.
   *
   * @param found  the report names ballistic missiles over Kyiv
   * @param status its HTTP code
   * @param error  "" after a good answer
   */
  void finish(bool found,int status,const char* error,uint32_t now) {
    const bool ok=textEmpty(error);
    // A line that was read counts also when the time ran out right after it.
    if(found)found_=true;
    if(!ok)mark_[0]=0;   // the next report is read whole
    at_=now;
    pauseSec_=ok?kPollSec:status==403||status==429?kRefusedSec:kRetrySec;
    error_=error;
  }
  /** Ballistic missiles were named; stays so until the alert ends. */
  bool found() const { return found_; }
  /** When the alert began (localMinutes()), -1: not known. */
  int32_t start() const { return start_; }
  /** "" after a good report, else a short English reason. */
  const char* error() const { return error_; }
  /** "Last-Modified" of the last good report, "" when there is none. */
  char* mark() { return mark_; }

 private:
  uint32_t at_=0;
  const char* error_="not checked";
  int32_t start_=-1,number_=-1;
  uint8_t pauseSec_=0;   // before the next request; 0: none was sent yet
  bool found_=false;
  char mark_[kDateMarkSize]={};
};
}  // namespace uspmini
