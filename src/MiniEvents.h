#pragma once
// Events and reminders of the owner (docs/EVENTS.md): birthdays, a visit to
// the doctor, the day the rubbish is taken away.
//
// There are two lists in the same format: the owner's own one, written on
// the settings page and saved with the settings, and one that a home server
// sends to /api/events, for example from a calendar. The panel never asks
// for a calendar itself and sends the events nowhere.
//
// A list is a text of up to 8 lines and 512 bytes, one event in a line:
//
//   2027-01-05 18:30 n 30 Dentist
//   2027-03-08 --:-- y 0 Mother's birthday
//   |          |     | |  the text, 1 to 48 bytes of UTF-8
//   |          |     | minutes the reminder comes before, 0..10080; "-": none
//   |          |     repeat: n never, d day, w week, m month, y year
//   |          start by the panel's clock; "--:--": the whole day
//   the first day
//
// The reminder of a whole day counts from 9 in the morning of that day. An
// event that repeats on a day a month does not have (the 31st) is left out
// in that month.
//
// Plain C++ without the chip: tested on a computer (tests/test_events.cpp).
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "MiniJsonText.h"        // validUtf8Text()
#include "MiniPowerCalendar.h"   // dayIndex(), monthDays()

// A build with -D USP_MINI_EVENTS=0 has no events and no reminders, and
// neither has one without the sports screen that shows them.
#ifndef USP_MINI_EVENTS
#if defined(USP_MINI_SPORTS) && !USP_MINI_SPORTS
#define USP_MINI_EVENTS 0
#else
#define USP_MINI_EVENTS 1
#endif
#endif
#if USP_MINI_EVENTS && defined(USP_MINI_SPORTS) && !USP_MINI_SPORTS
#error "Events need the sports screen: leave out USP_MINI_EVENTS or USP_MINI_SPORTS=0"
#endif

namespace uspmini {

constexpr size_t kEventListBytes = 512;   // longest list
constexpr int kEventLines = 8;            // most events of one list
constexpr size_t kEventTextBytes = 48;    // longest text, about 24 Cyrillic letters
constexpr long kEventBeforeMax = 7L * 1440;   // a reminder at most a week before
constexpr int kEventShownMin = 60;        // an event stays an hour after its start
constexpr int kWholeDayHour = 9;          // reminders of a whole day count from 9:00
constexpr uint8_t kReminderShownSec = 30;    // how long a reminder stays on the screen
constexpr uint32_t kReminderLateSec = 300;   // a reminder is still shown so long after the start
// A home server sends its list again and again; one not renewed for a day
// is dropped, so a cancelled event does not stay.
constexpr uint32_t kHomeEventsMs = 24UL * 3600 * 1000;

/** One event as it is written in a list. */
struct PanelEvent {
  int year = 0, month = 0, day = 0;   // the first day
  int minute = -1;                    // start, minutes after midnight; -1: the whole day
  char repeat = 'n';                  // n, d, w, m or y
  int before = -1;                    // reminder, minutes before; -1: none
  char text[kEventTextBytes + 1] = "";
  // Without a constructor of its own the compiler keeps a ready copy of
  // the values above in RAM, one for each source file that uses them.
  PanelEvent() {}
};

/** An event at its next time. */
struct NextEvent {
  time_t start = 0;    // its start; for a whole day: midnight of that day
  bool wholeDay = false;
  char text[kEventTextBytes + 1] = "";
};

/** Read `digits` digits at `at` as a number; -1 when there are others. */
inline int eventNumber(const char* at, int digits) {
  int value = 0;
  for (int i = 0; i < digits; ++i) {
    if (at[i] < '0' || at[i] > '9') return -1;
    value = value * 10 + at[i] - '0';
  }
  return value;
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
inline time_t eventTime(int year, int month, int day, int minute) {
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

/** Read the number of minutes, or "-", between `at` and `end`. */
inline bool readEventBefore(const char* at, const char* end, int& out) {
  const size_t size = size_t(end - at);
  if (size == 1 && *at == '-') { out = -1; return true; }
  if (size < 1 || size > 5) return false;
  const int value = eventNumber(at, int(size));
  if (value < 0 || value > kEventBeforeMax) return false;
  out = value;
  return true;
}

/** Read one line of `size` bytes, without its line end, into `out`. */
inline bool readEventLine(const char* line, size_t size, PanelEvent& out) {
  // "2027-01-05 18:30 n " is 19 bytes, then the minutes and the text.
  if (size < 22 || line[4] != '-' || line[7] != '-' || line[10] != ' ' || line[13] != ':' ||
      line[16] != ' ' || line[18] != ' ') return false;
  out.year = eventNumber(line, 4);
  out.month = eventNumber(line + 5, 2);
  out.day = eventNumber(line + 8, 2);
  if (out.year < 2020 || out.year > 2099 || out.month < 1 || out.month > 12 || out.day < 1 ||
      out.day > monthDays(out.year, out.month)) return false;
  out.minute = -1;
  if (memcmp(line + 11, "--:--", 5) != 0) {
    const int hour = eventNumber(line + 11, 2), minute = eventNumber(line + 14, 2);
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59) return false;
    out.minute = hour * 60 + minute;
  }
  out.repeat = line[17];
  if (!out.repeat || !strchr("ndwmy", out.repeat)) return false;
  const char* end = line + size;
  const char* space = static_cast<const char*>(memchr(line + 19, ' ', size - 19));
  if (!space || !readEventBefore(line + 19, space, out.before)) return false;
  const size_t length = size_t(end - space - 1);
  if (length < 1 || length > kEventTextBytes) return false;
  memcpy(out.text, space + 1, length);
  out.text[length] = 0;
  return validUtf8Text(out.text, length);
}

/**
 * Read the event at `at` of a list and move `at` to the next line.
 *
 * @return false at the end of the list, or at a line that is not an event.
 */
inline bool nextEventLine(const char*& at, PanelEvent& out) {
  if (!at || !*at) return false;
  const char* end = strchr(at, '\n');
  const size_t size = end ? size_t(end - at) : strlen(at);
  if (!readEventLine(at, size, out)) return false;
  at = end ? end + 1 : at + size;
  return true;
}

/** True for a list the panel takes: "" or up to 8 lines, each an event. */
inline bool validEventList(const char* list) {
  if (!list || strlen(list) > kEventListBytes) return false;
  PanelEvent event;
  const char* at = list;
  int count = 0;
  while (nextEventLine(at, event)) ++count;
  return !*at && count <= kEventLines;
}

/**
 * The start of `event` on the first of its days that is not over at
 * `after`: its start is later than `after` (for a whole day: the end of the
 * day). 0 when there is none.
 */
inline time_t eventStart(const PanelEvent& event, time_t after) {
  struct tm today;
  localtime_r(&after, &today);
  const int minute = event.minute < 0 ? 0 : event.minute;
  // A whole day is over at its end.
  const int endMinute = event.minute < 0 ? 1440 : minute;
  int year = event.year, month = event.month, day = event.day;
  const time_t first = eventTime(year, month, day, minute);
  if (eventTime(year, month, day, endMinute) > after) return first;
  if (event.repeat == 'n') return 0;
  // Start the search at `after`, not at the first day years ago.
  const int thisYear = today.tm_year + 1900, thisMonth = today.tm_mon + 1;
  if (event.repeat == 'd' || event.repeat == 'w') {
    year = thisYear; month = thisMonth; day = today.tm_mday;
    if (event.repeat == 'w') {
      struct tm start;
      localtime_r(&first, &start);
      day += (start.tm_wday - today.tm_wday + 7) % 7;
    }
  } else {
    year = thisYear;
    if (event.repeat == 'm') month = thisMonth;
  }
  // At most 8 steps: 29 February comes after 8 years at the latest.
  for (int step = 0; step <= 8; ++step) {
    const bool days = event.repeat == 'd' || event.repeat == 'w';
    if ((days || day <= monthDays(year, month)) &&
        eventTime(year, month, day, endMinute) > after)
      return eventTime(year, month, day, minute);
    if (event.repeat == 'd') ++day;
    else if (event.repeat == 'w') day += 7;
    else if (event.repeat == 'y') ++year;
    else if (++month > 12) { month = 1; ++year; }
  }
  return 0;
}

/**
 * When the reminder of `event` at its time `start` is due. For a whole day
 * it is counted by the panel's clock, so "1 day before" is always 9:00 of
 * the day before, also when the clocks change in between.
 */
inline time_t reminderMoment(const PanelEvent& event, time_t start) {
  if (event.minute >= 0) return start - time_t(event.before) * 60;
  struct tm day;
  localtime_r(&start, &day);
  return eventTime(day.tm_year + 1900, day.tm_mon + 1, day.tm_mday,
                   kWholeDayHour * 60 - event.before);
}

/**
 * Collect the next events of two lists into `out`, the nearest first.
 *
 * @param now   the panel's clock, Unix seconds.
 * @return how many there are, at most N.
 */
template <int N>
int nextEvents(const char* own, const char* home, time_t now, NextEvent (&out)[N]) {
  int count = 0;
  const char* const lists[] = {own, home};
  for (const char* at : lists) {
    PanelEvent event;
    while (nextEventLine(at, event)) {
      // A timed event stays on the screen for an hour after its start.
      const time_t after = event.minute < 0 ? now : now - kEventShownMin * 60;
      const time_t start = eventStart(event, after);
      if (!start) continue;
      int place = count;
      while (place > 0 && out[place - 1].start > start) --place;
      if (place >= N) continue;
      if (count < N) ++count;
      for (int i = count - 1; i > place; --i) out[i] = out[i - 1];
      out[place].start = start;
      out[place].wholeDay = event.minute < 0;
      memcpy(out[place].text, event.text, sizeof(event.text));
    }
  }
  return count;
}

/** One reminder that may be shown now. */
struct Reminder {
  time_t start = 0;    // the start of what it is about
  bool wholeDay = false;
  char text[80];       // an event, or the longest race name with its session
  // `char text[80] = ""` would keep 80 bytes of zeros in RAM to copy from.
  Reminder() { text[0] = 0; }
};

// The most reminders that can be due at one and the same moment: every
// event of both lists, one session of a race weekend (they start one after
// the other) and four matches (checked in MiniMode.cpp).
constexpr uint8_t kReminderSameMoment = 2 * kEventLines + 1 + 4;

/** The last reminders shown: all that is kept between two searches. */
struct ReminderMark {
  uint32_t moment = 0;   // when they were due, Unix seconds; 0: no search yet
  uint8_t count = 0;     // how many of that moment were shown
  uint16_t keys[kReminderSameMoment] = {};   // and which: reminderKey()
  /**
   * True when the reminder of that moment with this key may not be shown:
   * it was shown, or there is no room left to remember it. The room is
   * enough for all that can be due together; only lists that change again
   * and again within that moment can use it up.
   */
  bool holds(uint16_t key) const {
    for (uint8_t i = 0; i < count; ++i) if (keys[i] == key) return true;
    return count == kReminderSameMoment;
  }
};

/**
 * A number that tells one reminder from another: made of its start and its
 * text (FNV-1a, folded to 16 bits to save RAM). It does not depend on the
 * place in a list, so a list may be sent again, put in another order or
 * made shorter at any time. Two different events of the same moment get the
 * same number by a chance of 1 in 65536; then only the first is shown.
 */
inline uint16_t reminderKey(time_t start, const char* text) {
  uint32_t key = (2166136261u ^ uint32_t(start)) * 16777619u;
  for (; *text; ++text) key = (key ^ uint8_t(*text)) * 16777619u;
  return uint16_t(key ^ (key >> 16));
}

/**
 * One search for the reminder to show now. Offer it everything that has a
 * reminder; it keeps the earliest one that is due and was not shown yet.
 *
 * A reminder that could not be shown in time, for example during an alert,
 * stays due until five minutes after the start. What was due before the
 * first search, when the panel was switched on, is not shown.
 */
class ReminderSearch {
 public:
  ReminderSearch(ReminderMark& last, time_t now) : last_(last), now_(now) {
    if (!last.moment) last.moment = uint32_t(now);
  }
  /**
   * Offer the event `text` that starts at `start`, reminded `before`
   * minutes earlier. The same event in both lists is reminded of once.
   *
   * @return true when it is the one to show so far: the caller then fills
   *         in its own text.
   */
  bool offer(time_t start, int before, const char* text) {
    return before >= 0 && offerAt(start, start - time_t(before) * 60, text);
  }
  /**
   * Offer an event of a list. A whole day counts from 9:00 of that day.
   *
   * Several of its times can have a reminder due: with "every day, a day
   * before" tomorrow's is due while today's event is not over yet. They are
   * offered one after the other, at most nine: every day, a week before.
   *
   * @return its start, when it is the one to show so far; else 0.
   */
  time_t offerEvent(const PanelEvent& event) {
    if (event.before < 0) return 0;
    PanelEvent timed = event;
    if (event.minute < 0) timed.minute = kWholeDayHour * 60;
    time_t start = now_ - time_t(kReminderLateSec);
    while ((start = eventStart(timed, start)) != 0) {
      const time_t moment = reminderMoment(event, start);
      if (moment > now_) return 0;   // and so are all later ones
      if (offerAt(start, moment, event.text)) return start;
    }
    return 0;
  }
  bool found() const { return moment_ != 0; }
  /** The found reminder is on the screen: do not offer it again. */
  void shown() {
    if (last_.moment != uint32_t(moment_)) last_.count = 0;
    last_.moment = uint32_t(moment_);
    last_.keys[last_.count++] = key_;   // there is room: see holds()
  }

 private:
  // Offer what starts at `start` and has its reminder at `moment`.
  bool offerAt(time_t start, time_t moment, const char* text) {
    if (moment > now_ || now_ >= start + time_t(kReminderLateSec)) return false;
    const time_t shown = time_t(last_.moment);
    if (moment < shown || (found() && moment >= moment_)) return false;
    const uint16_t key = reminderKey(start, text);
    if (moment == shown && last_.holds(key)) return false;
    moment_ = moment;
    key_ = key;
    return true;
  }

  ReminderMark& last_;
  const time_t now_;
  time_t moment_ = 0;
  uint16_t key_ = 0;
};
}  // namespace uspmini
