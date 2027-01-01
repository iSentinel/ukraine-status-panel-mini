#pragma once
// Backup source of the outage schedule: the public files of the project
// outage-data-ua (https://github.com/uapowerguardkit/outage-data-ua), one
// JSON file for each region. The panel asks it only while SvitloPulse, the
// main source, gives no good answer or has no plan for today
// (MiniPowerPoll.h).
//
// A file is large (Kyiv: 300 KB), so the panel asks only for parts of it:
//   1. the end of the file (BackupNoteScan): did the last update of the
//      file go well, and does the operator say that emergency outages have
//      put the schedule off;
//   2. the beginning (BackupPlanScan): the schedule of today, and that of
//      tomorrow in every region but Kyiv;
//   3. for Kyiv in the evening, the part after it with tomorrow's schedule.
// Each part is read byte by byte and is never kept in memory. All parts must
// come from the same version of the file (MiniFilePart.h).
//
// Plain code with no network calls. Tests: tests/test_power_backup.cpp.
#include <stdint.h>
#include <string.h>
#include "MiniFlashText.h"
#include "MiniTextFinder.h"
#include "MiniPowerIds.h"
#include "MiniPowerKeep.h"
#include "MiniPowerSnapshot.h"

namespace uspmini {

constexpr char kBackupUrlBase[] USP_FLASH =
    "https://raw.githubusercontent.com/uapowerguardkit/outage-data-ua/main/data/";

// GitHub keeps a copy of a file for up to 5 minutes, and the files change
// at most about every 5 minutes: a copy up to 10 minutes old is good.
constexpr uint32_t kBackupMaxAgeSec = 600;

// The parts of a file, as the panel asks for them (HTTP "Range"). In all
// 3857 versions of the files from 20 November to 24 December 2026 the
// message and the result of the update were in the last 1669 bytes. One day
// took at most 34.5 KB in Kyiv (60 groups) and 10.5 KB elsewhere, and both
// days ended before byte 68,628. The second and the third part overlap, so
// the name of tomorrow is always whole in one of them.
constexpr char kBackupNoteRange[] USP_FLASH = "bytes=-4096";
constexpr char kBackupPlanRange[] USP_FLASH = "bytes=0-36863";
constexpr char kBackupTomorrowRange[] USP_FLASH = "bytes=32768-73727";

// Longest region name with its zero byte ("ivano-frankivsk").
constexpr size_t kBackupRegionSize = 16;

// The operators of SvitloPulse, each with the file that has the same groups:
// the texts stand one after another, an empty one ends the list.
//
// Checked on 2026-12-24 by comparing the groups of both sources; Chernivtsi
// was added on 2026-12-30 (SvitloPulse has no groups for it, and the file
// names them "1" to "12", not "1.1"). Left out on purpose: "cek-dnipro" (the
// file of that region holds only the groups of DTEK, which have other hours)
// and Vinnytsia (its file is new and was not compared yet). The other
// operators have no file.
constexpr char kBackupFiles[] USP_FLASH =
    "cherkasyoblenergo\0cherkasy\0"
    "chernihivoblenergo\0chernihiv\0"
    "chernivtsioblenergo\0chernivtsi\0"
    "dtek-dnem\0dnipro\0"
    "dtek-kem\0kyiv\0"
    "dtek-krem\0kyiv-region\0"
    "dtek-oem\0odesa\0"
    "kharkivoblenergo\0kharkiv\0"
    "khmelnytskoblenergo\0khmelnytskyi\0"
    "kirovohradoblenergo\0kirovohrad\0"
    "lvivoblenergo\0lviv\0"
    "mykolaivoblenergo\0mykolaiv\0"
    "poltavaoblenergo\0poltava\0"
    "prykarpattiaoblenergo\0ivano-frankivsk\0"
    "rivneoblenergo\0rivne\0"
    "sumyoblenergo\0sumy\0"
    "ternopiloblenergo\0ternopil\0"
    "volynoblenergo\0volyn\0"
    "zakarpattiaoblenergo\0zakarpattia\0"
    "zaporizhzhiaoblenergo\0zaporizhzhia\0"
    "zhytomyroblenergo\0zhytomyr\0";

/** The text after `text` in kBackupFiles. */
inline const char* nextBackupText(const char* text) {
  while (USP_TEXT_BYTE(text, 0)) ++text;
  return text + 1;
}

/**
 * Find the file of the backup source for an operator.
 *
 * @param op      operator id of SvitloPulse, for example "dtek-kem".
 * @param region  gets the name of the file without ".json"; "" when the
 *                backup source does not know this operator.
 * @return true when there is a file.
 */
inline bool backupRegion(const char* op, char (&region)[kBackupRegionSize]) {
  region[0] = 0;
  // The list is in flash, so it is read byte by byte.
  const char* text = kBackupFiles;
  while (USP_TEXT_BYTE(text, 0)) {
    size_t at = 0;
    while (op[at] && op[at] == char(USP_TEXT_BYTE(text, at))) ++at;
    const bool found = !op[at] && !USP_TEXT_BYTE(text, at);
    text = nextBackupText(text);
    if (found) {
      for (at = 0; at < sizeof(region) - 1 && USP_TEXT_BYTE(text, at); ++at)
        region[at] = char(USP_TEXT_BYTE(text, at));
      region[at] = 0;
      return true;
    }
    text = nextBackupText(text);
  }
  return false;
}

/**
 * Reads the end of a file: the operator's message ("attention") and the
 * result of the last update ("lastUpdateStatus").
 *
 * The part starts in the middle of the file, so it is not whole JSON. A
 * quotation mark inside a JSON text is written as \", so the names below
 * can only be found as names.
 */
class BackupNoteScan {
 public:
  static constexpr uint32_t kBytes = 4096;   // the part asked for

  /** Take the next byte. Always true: any text may stand before the names. */
  bool feed(char c) {
    switch (step_) {
      case Step::Message:
        if (finder_.feed(c, PSTR("\"attention\":"))) step_ = Step::Words;
        break;
      case Step::Words:
        noteWords(c);
        if (finder_.feed(c, PSTR("\"lastUpdateStatus\":"))) step_ = Step::Result;
        break;
      case Step::Result:
        if (finder_.feed(c, PSTR("\"ok\":"))) step_ = Step::Value;
        break;
      case Step::Value:
        if (c == ' ') break;
        good_ = c == 't';   // true
        step_ = Step::Done;
        break;
      case Step::Done:
        break;
    }
    return true;
  }

  /** True when everything needed was read; the rest may be left unread. */
  bool done() const { return step_ == Step::Done; }

  /** True when the last update of the file went well. */
  bool good() const { return good_; }
  /** True when the message says that the plan is not in force or in doubt. */
  bool emergency() const { return emergency_; }

 private:
  /**
   * Look for the words that mean "do not rely on the hours of the plan".
   * The first letters are left out: they may be capital ones, and a text
   * must not begin again inside itself (TextFinder).
   */
  void noteWords(char c) {
    // "Екстрені" or "екстрені" (emergency) outages.
    if (extreme_.feed(c, PSTR("кстрен"))) emergency_ = true;
    // "Діє розклад аварійних відключень": the same in Poltava. "Аварійні
    // роботи" (a repair) are not meant.
    if (accident_.feed(c, PSTR("рійних відключ"))) emergency_ = true;
    // "Графік може не діяти": the source doubts the plan itself.
    if (doubt_.feed(c, PSTR("може не діяти"))) emergency_ = true;
  }

  enum class Step : uint8_t { Message, Words, Result, Value, Done };
  Step step_ = Step::Message;
  TextFinder finder_, extreme_, accident_, doubt_;
  bool emergency_ = false, good_ = false;
};

/**
 * Finds when the file last changed: "lastUpdated":"2026-12-25T13:41:13.231Z",
 * near its beginning. When the source could not read a new schedule of the
 * operator, the file and this time stay as they were.
 */
class BackupTimeScan {
 public:
  /** Take the next byte of the file. */
  void feed(char c) {
    switch (step_) {
      case Step::Name:
        if (finder_.feed(c, PSTR("\"lastUpdated\":"))) step_ = Step::Quote;
        break;
      case Step::Quote:
        if (c != ' ') step_ = c == '"' ? Step::Text : Step::Done;
        break;
      case Step::Text:
        if (c == '"') finish();
        else if (length_ < sizeof(text_)) text_[length_++] = c;
        else step_ = Step::Done;   // too long for a time
        break;
      case Step::Done:
        break;
    }
  }

  /** UTC time in seconds; 0 when the file has none that can be read. */
  uint32_t time() const { return time_; }

 private:
  void finish() {
    step_ = Step::Done;
    Stamp stamp;
    if (parseStamp(text_, text_ + length_, stamp) && calendarEpoch(stamp.epoch))
      time_ = uint32_t(stamp.epoch);
  }

  enum class Step : uint8_t { Name, Quote, Text, Done };
  Step step_ = Step::Name;
  TextFinder finder_;
  uint8_t length_ = 0;
  char text_[32];
  uint32_t time_ = 0;
};

/**
 * Finds the day the source has read the operator's schedule for:
 * "today": 1798668000, the time of its midnight in Kyiv.
 */
class BackupTodayScan {
 public:
  /** Take the next byte of the file. */
  void feed(char c) {
    if (step_ == Step::Name) {
      if (finder_.feed(c, PSTR("\"today\":"))) step_ = Step::Number;
    } else if (step_ == Step::Number && (c != ' ' || day_)) {
      if (c >= '0' && c <= '9' && day_ < 400000000) day_ = day_ * 10 + uint32_t(c - '0');
      else step_ = Step::Done;
    }
  }

  /** The midnight in UTC seconds; 0 when it was not found. */
  uint32_t midnight() const { return step_ == Step::Done ? day_ : 0; }

 private:
  enum class Step : uint8_t { Name, Number, Done };
  Step step_ = Step::Name;
  TextFinder finder_;
  uint32_t day_ = 0;
};

/**
 * Turn the 48 half-hours of a day into the intervals the panel draws.
 *
 * @param half     what is planned in each half-hour.
 * @param with_on  also keep the intervals with power. Without them these
 *                 hours count as "nothing is known".
 * @param day      gets the intervals, or none when they do not fit.
 * @return false when there are more intervals than a day can hold.
 */
inline bool backupIntervals(const PowerSlot (&half)[48], bool with_on, PowerDay& day) {
  constexpr unsigned kRoom = sizeof(day.slots) / sizeof(day.slots[0]);
  day.count = 0;
  for (unsigned from = 0, to; from < 48; from = to) {
    for (to = from + 1; to < 48 && half[to] == half[from]; ++to) {}
    if (!with_on && half[from] == PowerSlot::NotPlanned) continue;
    if (day.count == kRoom) {
      day.count = 0;
      return false;
    }
    day.slots[day.count++] = {uint16_t(from * 30), uint16_t(to * 30), half[from]};
  }
  return true;
}

/** UTC time of the midnight in Kyiv that begins the day `date`. */
inline int64_t kyivMidnight(Civil date) {
  const int64_t utc = dayIndex(date) * 86400;
  // The clocks change at 01:00 UTC, so three hours before midnight UTC the
  // offset is still the one of that midnight in Kyiv.
  return utc - kyivOffset(utc - 3 * 3600) * 60;
}

/**
 * Reads the schedule of one group for today and, when it is published, for
 * tomorrow. The file looks like this ("1" is 00:00 to 01:00):
 *   {"regionId":"kyiv","lastUpdated": ... , "fact":{"data":{"1798063200":{
 *     "GPV10.1":{"1":"yes","2":"no","3":"first", ...}, ...}, ...}, ...},
 *    "preset":{ ...
 * A day has the time of its midnight in Kyiv as its name. The scan looks for
 * the names of today and tomorrow only, so an old file never passes for a
 * current one, and it can start in the middle of the file.
 */
class BackupPlanScan {
 public:
  // Largest part asked for at once.
  static constexpr uint32_t kBytes = 40960;

  /**
   * @param group  group number, for example "10.1"; must stay valid.
   * @param now    current UTC time in seconds.
   */
  BackupPlanScan(const char* group, int64_t now) : group_(group) {
    const Civil today = kyivDay(now);
    if (!transitionDay(today)) midnight_ = uint32_t(kyivMidnight(today));
    lookFor(0, today);
    lookFor(1, nextDay(today));
  }

  /**
   * Take the next byte.
   *
   * @return false when the text cannot be a file of the backup source.
   */
  bool feed(char c) {
    if (!in_day_) return findDay(c);
    if (quoted_) return textByte(c);
    switch (c) {
      case '"': quoted_ = true; length_ = 0; return true;
      case ':': name(); value_ = true; return true;
      case ',': value_ = false; return true;
      case '{': return open();
      case '}': return close();
      default: return true;
    }
  }

  /** True when nothing more can follow: the rest may be left unread. */
  bool done() const { return done_; }
  /** The schedule of today; `count` is 0 when it was not found. */
  const PowerDay& today() const { return days_[0]; }
  /** The schedule of tomorrow; `count` is 0 when it was not found. */
  const PowerDay& tomorrow() const { return days_[1]; }
  /**
   * True when the operator has not published a schedule for today: the
   * source has read the operator's page today, and the file has no such day
   * at all. A day without the chosen group is something else.
   */
  bool awaited() const {
    return midnight_ && !today_seen_ && done_ &&
           (today_.midnight() == midnight_ || days_[1].count);
  }
  /** When the file last changed (UTC seconds); 0 when it was not found. */
  uint32_t changedAt() const { return time_.time(); }

 private:
  /** Prepare the name of a day (0 today, 1 tomorrow) as it is in the file. */
  void lookFor(unsigned index, Civil date) {
    days_[index].date = dateId(date);
    // On the two days a year when the clocks change, the hours of the file
    // cannot be told apart. Such a day is not looked for: this byte is
    // never in a JSON file.
    if (transitionDay(date)) strcpy(name_[index], "\x01");
    else USP_SNPRINTF(name_[index], sizeof(name_[index]), "\"%lu\":",
                      static_cast<unsigned long>(kyivMidnight(date)));
  }

  /** Between the days: wait for the name of one, or for the end of them. */
  bool findDay(char c) {
    time_.feed(c);
    today_.feed(c);
    for (unsigned i = 0; i < 2; ++i) {
      if (!day_finder_[i].feed(c, name_[i])) continue;
      index_ = uint8_t(i);
      if (!i) today_seen_ = true;
      in_day_ = true;
      in_group_ = quoted_ = value_ = wanted_ = false;
      depth_ = 0;
    }
    if (end_finder_.feed(c, PSTR("\"preset\":"))) done_ = true;
    return true;
  }

  bool textByte(char c) {
    if (c == '"') {
      quoted_ = false;
      text_[length_ < sizeof(text_) ? length_ : 0] = 0;   // too long: ""
      return !value_ || !in_group_ || hourValue();
    }
    // A text that does not fit is none of those looked for: it is cut to "".
    if (length_ < sizeof(text_)) text_[length_++] = c;
    return true;
  }

  /** A name was read: the group, or an hour inside it. */
  void name() {
    if (in_group_) {
      hour_ = hourNumber();
      return;
    }
    wanted_ = depth_ == 1 && text_[0] == 'G' && text_[1] == 'P' && text_[2] == 'V' &&
              !strcmp(text_ + 3, group_);
  }

  /** The text as an hour, 1 to 24; 0 when it is not one. */
  uint8_t hourNumber() const {
    unsigned value = 0;
    for (const char* p = text_; *p; ++p) {
      if (*p < '0' || *p > '9' || value > 24) return 0;
      value = value * 10 + unsigned(*p - '0');
    }
    return value <= 24 ? uint8_t(value) : 0;
  }

  bool open() {
    value_ = false;
    if (++depth_ > 2) return false;   // a day has groups, a group has hours
    if (depth_ == 2 && wanted_) {
      in_group_ = true;
      memset(half_, 0, sizeof(half_));   // PowerSlot::Unknown
    }
    return true;
  }

  bool close() {
    value_ = false;
    if (!depth_) return false;
    if (in_group_) return finishDay();
    if (!--depth_) in_day_ = false;   // this day has no such group
    return true;
  }

  /** One value inside the group: what is planned in that hour. */
  bool hourValue() {
    if (!hour_) return false;
    const auto On = PowerSlot::NotPlanned, Off = PowerSlot::Off, Maybe = PowerSlot::Possible;
    if (USP_TEXT_IS(text_, "yes")) return setHour(On, On);
    if (USP_TEXT_IS(text_, "no")) return setHour(Off, Off);
    if (USP_TEXT_IS(text_, "first")) return setHour(Off, On);
    if (USP_TEXT_IS(text_, "second")) return setHour(On, Off);
    if (USP_TEXT_IS(text_, "maybe")) return setHour(Maybe, Maybe);
    if (USP_TEXT_IS(text_, "mfirst")) return setHour(Maybe, On);
    if (USP_TEXT_IS(text_, "msecond")) return setHour(On, Maybe);
    return false;
  }

  /** Note both halves of the hour. Always true. */
  bool setHour(PowerSlot first, PowerSlot second) {
    half_[2 * hour_ - 2] = first;
    half_[2 * hour_ - 1] = second;
    return true;
  }

  /** The group was read: keep its day when all 24 hours are known. */
  bool finishDay() {
    for (const auto slot : half_)
      if (slot == PowerSlot::Unknown) return false;
    PowerDay& day = days_[index_];
    if (!backupIntervals(half_, true, day) && !backupIntervals(half_, false, day)) return false;
    in_day_ = false;
    if (index_) done_ = true;   // tomorrow comes after today in the file
    return true;
  }

  const char* group_;
  PowerDay days_[2];
  PowerSlot half_[48]{};
  char name_[2][16];                // "\"1798063200\":" for each day
  char text_[4 + kGroupIdMax]{};    // the last name or value: "GPV" and a group
  TextFinder day_finder_[2], end_finder_;
  BackupTimeScan time_;
  BackupTodayScan today_;
  uint32_t midnight_ = 0;           // of today; 0 when the clocks change
  uint8_t length_ = 0, depth_ = 0, hour_ = 0, index_ = 0;
  bool in_day_ = false, in_group_ = false, today_seen_ = false;
  bool quoted_ = false, value_ = false, wanted_ = false, done_ = false;
};

/**
 * Put a schedule of the backup source into use.
 *
 * The file has no time of its last check, only the time of its last change,
 * and a schedule may stay the same all day. So the schedule counts as
 * checked at `now`: it is for today's date and the last update went well.
 *
 * @param scan       a scan with a schedule for today.
 * @param emergency  emergency outages: the schedule is shown but not in force.
 * @param now        current UTC time in seconds.
 * @param s          what the panel shows; its schedule for tomorrow stays
 *                   when the backup source has none.
 */
inline void useBackupPlan(const BackupPlanScan& scan, bool emergency, int64_t now,
                          PowerSnapshot& s) {
  PowerSnapshot next;
  next.today = scan.today();
  next.tomorrow = scan.tomorrow();
  if (!next.tomorrow.count) {
    const PowerDay* known = storedPowerDay(s, dateId(nextDay(kyivDay(now))));
    if (known) next.tomorrow = *known;
  }
  next.snapshotAt = next.operatorAt = now;
  next.changedAt = scan.changedAt();
  next.fresh = next.matchingSummary = next.backup = true;
  next.reportedPlan = !emergency;
  next.emergency = emergency;
  s = next;
}

/**
 * Note that the operator has not published today's schedule yet, as the
 * backup source says (BackupPlanScan::awaited()). A schedule for today that
 * is already known stays, and so does a good answer of the main source.
 */
inline void noteBackupAwaited(const BackupPlanScan& scan, int64_t now, PowerSnapshot& s) {
  const Civil today = kyivDay(now);
  if (storedPowerDay(s, dateId(today)) || (s.fresh && !s.backup)) return;
  PowerSnapshot next;
  next.tomorrow = scan.tomorrow();
  if (!next.tomorrow.count)
    if (const PowerDay* known = storedPowerDay(s, dateId(nextDay(today)))) next.tomorrow = *known;
  next.snapshotAt = now;
  next.waiting = true;
  s = next;
}
}  // namespace uspmini
