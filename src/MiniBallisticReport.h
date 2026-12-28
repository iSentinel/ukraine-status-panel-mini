#pragma once
// Ballistic missiles during an alert in Kyiv, from the public report of
// alerts.in.ua (docs/ALERT_SOURCES.md).
//
// Kyiv Digital says when an alert starts and ends, but it often names only
// "missile". The report has a list of threats with their places:
//   ## 4. THREAT ACTIVITY
//   - **21:22 — ballistic missiles** over m. Kyiv (м. Київ), ... — a message
// Such a line adds "ballistic" to the causes of the alert. The report never
// starts, ends or delays an alert, and a failed request changes nothing.
//
// Only plain C++ here: tests/test_ballistic_report.cpp.
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "MiniTextFinder.h"
#ifndef PSTR
#define PSTR(s) (s)   // on a computer (the host tests)
#endif

namespace uspmini {
// Room for "Last-Modified": "Mon, 28 Dec 2026 19:39:04 GMT".
constexpr size_t kDateMarkSize=30;
constexpr int kDayMinutes=1440;
// A line this much older than the alert still belongs to it: the message of
// the Air Force comes before the sirens.
constexpr int kBallisticBeforeMin=10;

/** The minute of the day in "21:22", or -1 when it is not a time. */
inline int minuteOfDay(const char* text) {
  const auto digit=[text](int at) { return text[at]>='0'&&text[at]<='9'?text[at]-'0':100; };
  const int hour=digit(0)*10+digit(1),minute=digit(3)*10+digit(4);
  return text[2]==':'&&hour<24&&minute<60?hour*60+minute:-1;
}

/**
 * True when a line with the time `line` belongs to an alert that began at
 * `start` (both are minutes of the day in Kyiv).
 *
 * The lines have no date, so the time is counted around midnight. A line up
 * to 10 minutes older than the alert belongs to it, and one up to 12 hours
 * younger than that.
 */
inline bool lineOfAlert(int line,int start) {
  const int after=(line-start+kBallisticBeforeMin+kDayMinutes)%kDayMinutes;
  return after<kDayMinutes/2;
}

/**
 * Looks for ballistic missiles over Kyiv in the report, byte by byte.
 *
 * Only the beginning of each line is kept: a line can name a hundred places.
 */
class BallisticScan {
 public:
  static constexpr uint32_t kBytes=98304;   // the longest report accepted

  /** `start`: the minute of the day when the alert began. */
  explicit BallisticScan(int start) : start_(start) {}

  /** Take the next byte. Always true: any text may stand in the report. */
  bool feed(char c) {
    if(c=='\n') {
      if(length_<sizeof(head_))readHeading();   // a longer line was looked at
      length_=0;
      places_=false;
    } else if(length_<sizeof(head_)) {
      head_[length_++]=c;
      if(length_==sizeof(head_)) {
        readHeading();
        startPlaces();
      }
    } else if(places_) {
      // The places end at the next dash; a message for people follows it.
      if(kyiv_.feed(c,PSTR("m. Kyiv (")))found_=true;
      if(dash_.feed(c,PSTR("\u2014")))places_=false;
    }
    return true;
  }
  /** True when the answer is known: the rest may be left unread. */
  bool done() const { return found_||ended_; }
  /** True when the report names ballistic missiles over Kyiv. */
  bool found() const { return found_; }

 private:
  bool headIs(size_t at,const char* text,size_t size) const {
    if(length_<at+size)return false;
    for(size_t i=0;i<size;++i)
      if(head_[at+i]!=char(USP_TEXT_BYTE(text,i)))return false;
    return true;
  }
  // The section of the threats begins at its heading and ends at the next.
  void readHeading() {
    if(inside_)ended_=headIs(0,PSTR("## "),3);
    else inside_=headIs(0,PSTR("## 4. THREAT ACTIVITY"),21);
  }
  // Does the line that begins now tell of ballistic missiles in this alert?
  void startPlaces() {
    places_=inside_&&!ended_&&headIs(0,PSTR("- **"),4)&&
        headIs(9,PSTR(" \u2014 ballistic missiles"),23)&&minuteOfDay(head_+4)>=0&&
        lineOfAlert(minuteOfDay(head_+4),start_);
    kyiv_=dash_=TextFinder{};
  }

  int start_;
  char head_[32];   // as long as "- **21:22 — ballistic missiles"
  uint8_t length_=0;
  bool inside_=false,ended_=false,places_=false,found_=false;
  TextFinder kyiv_,dash_;
};

/** When the report is asked for during one alert, and what it has said. */
class BallisticWatch {
 public:
  static constexpr uint32_t kPollMs=30000;
  static constexpr uint32_t kRetryMs=60000;     // after a failed request
  static constexpr uint32_t kRefusedMs=120000;  // after an answer 403 or 429

  // Without a constructor of its own the compiler keeps a ready copy of the
  // values below in RAM.
  BallisticWatch() {}
  /** Forget everything: the alert is over, or the place has changed. */
  void forget() { *this=BallisticWatch{}; }

  /**
   * Called after each good answer of Kyiv Digital.
   *
   * @param active there is an alert now
   * @param since  when it began, "2026-12-28 21:23:47" in Kyiv time. The
   *               first time of an alert that can be read is kept.
   */
  void follow(bool active,const char* since) {
    if(!active)forget();
    else if(start_<0&&since&&strlen(since)>=16)start_=int16_t(minuteOfDay(since+11));
  }
  /** True when the report should be read (again). */
  bool due(uint32_t now) const {
    return start_>=0&&!found_&&(!tried_||uint32_t(now-at_)>=delay_);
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
    tried_=true;
    at_=now;
    delay_=ok?kPollMs:status==403||status==429?kRefusedMs:kRetryMs;
    error_=error;
  }
  /** Ballistic missiles were named; stays so until the alert ends. */
  bool found() const { return found_; }
  /** The minute of the day when the alert began, -1: not known. */
  int start() const { return start_; }
  /** "" after a good report, else a short English reason. */
  const char* error() const { return error_; }
  /** "Last-Modified" of the last good report, "" when there is none. */
  char* mark() { return mark_; }

 private:
  uint32_t at_=0,delay_=0;
  const char* error_="not checked";
  int16_t start_=-1;
  bool tried_=false,found_=false;
  char mark_[kDateMarkSize]={};
};
}  // namespace uspmini
