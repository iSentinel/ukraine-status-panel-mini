#pragma once
// Reminders to take medicines (docs/MEDICINES.md). The owner writes down
// what to take, how much and when; the panel reminds and notes the answer.
// It gives no advice about doses and must not be the only reminder.
//
// The list is a text of up to 8 lines and 768 bytes, one medicine in a line:
//
//   1111100 2027-01-05 15:20 2027-01-12 08:00,20:00 Vitamin D|1 tablet
//   |       |                |          |           |         the dose, 0 to
//   |       |                |          |           |         48 bytes
//   |       |                |          |           the name, 1 to 48 bytes
//   |       |                |          one to four times of a day
//   |       |                the last day, "----------": no end
//   |       earlier times do not count: the medicine was not in the list yet
//   Monday to Sunday, 1: take it on this day. All 0: the medicine is paused
//
// One time of one day is called a dose here. Its state comes from the clock
// and from the owner's answer. The answers are lines of a small file, which
// is also the history:
//
//   T 1799128800 1799129520 Vitamin D|1 tablet|
//   | |          |          the medicine as it was then; the last "|" says
//   | |          |          that the whole line was written
//   | |          when it was answered
//   | the time of the dose, both in Unix seconds
//   T taken, S skipped, N nobody answered in time
//
// Empty lines between them mean nothing.
//
// Times are Unix seconds in 32 bits (enough until 2106): 64-bit ones take
// more flash.
//
// Plain C++ without the chip: tested on a computer (tests/test_meds.cpp).
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "MiniEvents.h"      // eventNumber(), eventTime(), USP_MINI_EVENTS
#include "MiniFlashText.h"   // USP_SNPRINTF(), USP_FLASH

// A build with -D USP_MINI_MEDS=0 has no medicines. They are shown on the
// sports screen beside the events, so they need the events.
#ifndef USP_MINI_MEDS
#define USP_MINI_MEDS USP_MINI_EVENTS
#endif
#if USP_MINI_MEDS && !USP_MINI_EVENTS
#error "Medicines need the events: set USP_MINI_MEDS=0 too"
#endif

namespace uspmini {

constexpr size_t kMedListBytes = 768;     // longest list
constexpr int kMedLines = 8;              // most medicines
constexpr int kMedTimes = 4;              // most times of a day of one medicine
constexpr size_t kMedTextBytes = 48;      // longest name and longest dose
constexpr int32_t kMedDueSec = 4L * 3600;    // so long the panel reminds of a dose
constexpr int32_t kMedRepeatSec = 10 * 60;   // a reminder nobody answered comes again
constexpr int kMedLaterMin = 30;          // the button "Later"
constexpr uint8_t kMedShownSec = 60;      // how long a reminder stays on the screen
// The longest time one write to the flash may take, as in MiniHistory.cpp.
constexpr uint32_t kMedWriteMs = 1000;
constexpr int32_t kMedBackSec = 24L * 3600;  // older doses are only in the history
constexpr size_t kMedFileBytes = 8192;    // largest file; there are two
// Line end, letter, two times, name|dose|, line end and the end mark.
constexpr size_t kMedLogLine = 1 + 2 + 11 + 11 + 2 * kMedTextBytes + 2 + 2;

/** One medicine as it is written in the list. */
struct Medicine {
  uint8_t days = 0;             // bit 0 Monday to bit 6 Sunday
  int32_t from = 0;             // the first minute that counts, see dayIndex()
  int32_t lastDay = 0;          // dayIndex() of the last day
  uint8_t times = 0;
  int minute[kMedTimes];        // minutes after midnight
  const char* text = nullptr;   // "Vitamin D|1 tablet" inside the list
  uint8_t nameBytes = 0, textBytes = 0;
  Medicine() {}
  /** Copy the name, or the dose, as a text of its own. */
  void copy(bool dose, char (&out)[kMedTextBytes + 1]) const {
    const size_t start = dose ? nameBytes + 1u : 0;
    const size_t size = dose ? textBytes - start : nameBytes;
    memcpy(out, text + start, size);
    out[size] = 0;
  }
};

/** Read "2027-01-05" as dayIndex(); -1 when it is no date. */
inline int32_t medDay(const char* at) {
  if (at[4] != '-' || at[7] != '-') return -1;
  const Civil day{eventNumber(at, 4), eventNumber(at + 5, 2), eventNumber(at + 8, 2)};
  return validCivil(day) ? int32_t(dayIndex(day)) : -1;
}

/** Read "18:30" as minutes after midnight; -1 when it is no time. */
inline int medMinute(const char* at) {
  const int hour = eventNumber(at, 2);
  if (hour < 0 || hour > 23 || at[2] != ':') return -1;
  const int minute = eventNumber(at + 3, 2);
  return minute < 0 || minute > 59 ? -1 : hour * 60 + minute;
}

/** Read "08:00,20:00 ": later times come later. Moves `at` past the space. */
inline bool readMedTimes(const char*& at, const char* end, Medicine& out) {
  for (out.times = 0; out.times < kMedTimes && end - at > 6; at += 6) {
    const int minute = medMinute(at);
    if (minute < 0 || (out.times && minute <= out.minute[out.times - 1])) return false;
    out.minute[out.times++] = minute;
    if (at[5] == ' ') { at += 6; return true; }
    if (at[5] != ',') return false;
  }
  return false;
}

/** Read "Vitamin D|1 tablet", `size` bytes at `at`. */
inline bool readMedText(const char* at, size_t size, Medicine& out) {
  const char* bar = static_cast<const char*>(memchr(at, '|', size));
  if (!bar || size > 2 * kMedTextBytes + 1) return false;
  const size_t name = size_t(bar - at), dose = size - name - 1;
  if (!name || name > kMedTextBytes || dose > kMedTextBytes || memchr(bar + 1, '|', dose))
    return false;
  out.text = at;
  out.nameBytes = uint8_t(name);
  out.textBytes = uint8_t(size);
  char copy[kMedTextBytes + 1];
  out.copy(false, copy);
  if (!validUtf8Text(copy, name)) return false;
  out.copy(true, copy);
  return validUtf8Text(copy, dose);
}

/** Read one line of `size` bytes, without its line end, into `out`. */
inline bool readMedLine(const char* line, size_t size, Medicine& out) {
  // The days, both dates and one time are 42 bytes, "X|" is the shortest text.
  if (size < 44 || line[7] != ' ' || line[18] != ' ' || line[24] != ' ' || line[35] != ' ')
    return false;
  out.days = 0;
  for (int i = 0; i < 7; ++i) {
    if (line[i] != '0' && line[i] != '1') return false;
    if (line[i] == '1') out.days |= uint8_t(1u << i);
  }
  const int32_t first = medDay(line + 8);
  const int minute = medMinute(line + 19);
  if (first < 0 || minute < 0) return false;
  out.from = first * 1440 + minute;
  out.lastDay = INT32_MAX;
  if (memcmp(line + 25, "----------", 10) != 0 && (out.lastDay = medDay(line + 25)) < 0)
    return false;
  const char* at = line + 36;
  const char* end = line + size;
  return readMedTimes(at, end, out) && readMedText(at, size_t(end - at), out);
}

/** Read the medicine at `at` and move `at` to the next line, as nextEventLine(). */
inline bool nextMedLine(const char*& at, Medicine& out) {
  if (!at || !*at) return false;
  const char* end = strchr(at, '\n');
  const size_t size = end ? size_t(end - at) : strlen(at);
  if (!readMedLine(at, size, out)) return false;
  at = end ? end + 1 : at + size;
  return true;
}

/** A number made of the name of a medicine (FNV-1a, folded to 16 bits). */
inline uint16_t doseKey(const char* name, size_t bytes) {
  uint32_t key = 2166136261u;
  while (bytes--) key = (key ^ uint8_t(*name++)) * 16777619u;
  return uint16_t(key ^ (key >> 16));
}

/**
 * True when two medicines may have a dose with the same key at the same time:
 * the panel could not tell which of them an answer is for.
 */
inline bool medsClash(const Medicine& a, const Medicine& b) {
  if (!(a.days & b.days) || a.from / 1440 > b.lastDay || b.from / 1440 > a.lastDay ||
      doseKey(a.text, a.nameBytes) != doseKey(b.text, b.nameBytes)) return false;
  for (uint8_t i = 0; i < a.times; ++i)
    for (uint8_t k = 0; k < b.times; ++k)
      if (a.minute[i] == b.minute[k]) return true;
  return false;
}

/**
 * True for a list the panel takes: "" or up to 8 lines, each a medicine, and
 * no two of them that clash.
 */
inline bool validMedList(const char* list) {
  if (!list || strlen(list) > kMedListBytes) return false;
  const char* const first = list;
  Medicine medicine, other;
  int count = 0;
  while (nextMedLine(list, medicine)) {
    const char* before = first;
    for (int i = 0; i < count; ++i)
      if (nextMedLine(before, other) && medsClash(medicine, other)) return false;
    if (++count > kMedLines) return false;
  }
  return !*list;
}

/** The state of a dose. The letters are sent to the page and are in the file. */
enum class DoseState : char {
  Ahead = 'A',     // its time has not come
  Due = 'D',       // the panel reminds of it
  Later = 'L',     // the owner asked to be reminded later
  Missed = 'N',    // nobody answered in time; it may still have been taken
  Taken = 'T',
  Skipped = 'S'
};

/** One dose of the list. */
struct Dose {
  uint32_t at = 0;
  uint16_t key = 0;    // tells apart the doses of one time, see medsClash()
  DoseState state = DoseState::Ahead;
  bool noted = false;  // the state is in the file
  bool today = false;  // by the panel's calendar
  uint32_t wake = 0;     // when to remind: `at`, or later when the owner asked
  Dose() {}
  bool answered() const { return state == DoseState::Taken || state == DoseState::Skipped; }
};

/**
 * The answers of the last day, kept in memory while the list has medicines.
 * A dose is found by its time in Unix seconds and its key. So it is the same
 * one after a restart, when the clock is set back, and in the hour that
 * comes twice in autumn.
 */
class DoseNotes {
 public:
  /** Fill in the state of `dose`, whose time and key are set. */
  void look(Dose& dose, uint32_t now) const {
    const Note* note = find(dose.at, dose.key);
    const char answer = note ? note->answer : 0;
    dose.wake = dose.at + (note ? note->laterMin * 60L : 0);
    dose.noted = answer != 0;
    if (answer == char(DoseState::Taken) || answer == char(DoseState::Skipped))
      dose.state = DoseState(answer);
    else if (dose.at > now) dose.state = DoseState::Ahead;
    else if (now - dose.at >= kMedDueSec) dose.state = DoseState::Missed;
    else dose.state = dose.wake > now ? DoseState::Later : DoseState::Due;
  }
  /** Keep the answer `state` (Taken, Skipped or Missed). */
  void answer(uint32_t at, uint16_t key, DoseState state) { place(at, key).answer = char(state); }
  /** Remind of this dose kMedLaterMin minutes after `now`. */
  void later(uint32_t at, uint16_t key, uint32_t now) {
    const long minutes = long(now - at) / 60 + kMedLaterMin;
    place(at, key).laterMin = uint8_t(minutes < 255 ? minutes : 255);   // past kMedDueSec
  }

 private:
  struct Note { uint32_t at; uint16_t key; char answer; uint8_t laterMin; };
  // All doses that can be asked for: those of today and of the day before.
  static constexpr uint8_t kRoom = 2 * kMedLines * kMedTimes;

  const Note* find(uint32_t at, uint16_t key) const {
    for (uint8_t i = 0; i < count_; ++i)
      if (notes_[i].at == at && notes_[i].key == key) return &notes_[i];
    return nullptr;
  }
  // The note of a dose; a new one takes the place of the oldest when full.
  Note& place(uint32_t at, uint16_t key) {
    if (const Note* old = find(at, key)) return const_cast<Note&>(*old);
    uint8_t to = count_;
    if (count_ < kRoom) ++count_;
    else for (uint8_t i = to = 0; i < kRoom; ++i) if (notes_[i].at < notes_[to].at) to = i;
    notes_[to] = {at, key, 0, 0};
    return notes_[to];
  }
  Note notes_[kRoom];
  uint8_t count_ = 0;
};

/**
 * Goes through the doses of a list that matter now: those of today and of
 * the last 24 hours. Medicine after medicine, not in the order of time.
 */
class DoseWalk {
 public:
  DoseWalk(const char* list, const DoseNotes& notes, uint32_t now)
      : at_(list), notes_(notes), now_(now) {
    struct tm local;
    const time_t clock = time_t(now);
    localtime_r(&clock, &local);
    today_ = int32_t(localSeconds(local) / 86400);
  }
  /** The next dose; false after the last one. */
  bool next(Dose& out) {
    for (;;) {
      if (slot_ >= medicine_.times) {
        slot_ = 0;
        if (++day_ > today_ && !nextMedicine()) return false;
      }
      const int minute = medicine_.minute[slot_++];
      if (!planned(minute)) continue;
      out.at = uint32_t(eventTime(1970, 1, int(day_) + 1, minute));
      if (now_ - out.at >= kMedBackSec && day_ < today_) continue;
      out.key = doseKey(medicine_.text, medicine_.nameBytes);
      out.today = day_ == today_;
      notes_.look(out, now_);
      return true;
    }
  }
  /** The medicine of the last dose. */
  const Medicine& medicine() const { return medicine_; }

 private:
  bool nextMedicine() {
    day_ = today_ - 1;
    return nextMedLine(at_, medicine_);
  }
  bool planned(int minute) const {
    return day_ * 1440 + minute >= medicine_.from && day_ <= medicine_.lastDay &&
           (medicine_.days >> ((day_ + 3) % 7) & 1);   // 1970-01-01 was a Thursday
  }
  const char* at_;
  const DoseNotes& notes_;
  const uint32_t now_;
  Medicine medicine_;
  int32_t today_ = 0;
  int32_t day_ = INT32_MAX - 1;   // so the first step reads the first medicine
  uint8_t slot_ = 0;
};

/** What the panel has to do now, found by checkDoses(). */
struct DoseCheck {
  uint8_t due = 0;        // doses to remind of
  bool fresh = false;     // one of them was not on the screen yet
  Dose missed;            // a dose to note as not answered; `at` 0: none
  char text[2 * kMedTextBytes + 2];   // and its line for the file
  DoseCheck() { text[0] = 0; }
};

/** Look through all doses. @param shownAt when the last reminder came. */
inline void checkDoses(const char* list, const DoseNotes& notes, uint32_t now, uint32_t shownAt,
                       DoseCheck& out) {
  DoseWalk walk(list, notes, now);
  Dose dose;
  while (walk.next(dose)) {
    if (dose.state == DoseState::Due) {
      ++out.due;
      // A time of the last reminder that is still to come is wrong: the
      // clock was set back.
      if (dose.wake > shownAt || shownAt > now) out.fresh = true;
    } else if (dose.state == DoseState::Missed && !dose.noted && !out.missed.at) {
      out.missed = dose;
      memcpy(out.text, walk.medicine().text, walk.medicine().textBytes);
      out.text[walk.medicine().textBytes] = 0;
    }
  }
}

/** One line of the panel's screen. */
struct DoseRow {
  Dose dose;
  const char* line = nullptr;   // the text "name|dose" inside the list
  uint8_t nameBytes = 0, textBytes = 0;
  DoseRow() {}
};

constexpr int kDoseRows = 4;   // as many as fit on the screen

/** The place of a dose on the screen: those nobody answered come last. */
inline uint32_t doseOrder(const Dose& dose) {
  return dose.at + (dose.state == DoseState::Missed ? 2u * kMedBackSec : 0u);
}

/**
 * Collect the doses for the screen: those that are due or still to come in
 * the order of time, then the ones of today nobody answered.
 *
 * @param dueOnly only what the reminder is about.
 * @return how many there are in all; `out` has the first of them.
 */
inline int doseRows(const char* list, const DoseNotes& notes, uint32_t now, bool dueOnly,
                    DoseRow (&out)[kDoseRows]) {
  int count = 0;
  DoseWalk walk(list, notes, now);
  Dose dose;
  while (walk.next(dose)) {
    if (dueOnly ? dose.state != DoseState::Due
                : dose.answered() || (dose.state == DoseState::Missed && !dose.today)) continue;
    int place = count < kDoseRows ? count : kDoseRows;
    ++count;
    for (; place > 0 && doseOrder(out[place - 1].dose) > doseOrder(dose); --place)
      if (place < kDoseRows) out[place] = out[place - 1];
    if (place >= kDoseRows) continue;
    const Medicine& medicine = walk.medicine();
    out[place].dose = dose;
    out[place].line = medicine.text;
    out[place].nameBytes = medicine.nameBytes;
    out[place].textBytes = medicine.textBytes;
  }
  return count;
}

/** Write "D 1799128800 12345 Vitamin D|1 tablet\n", a line for the page. */
inline int doseLine(const Dose& dose, const Medicine& medicine, char* out, size_t size) {
  return USP_SNPRINTF(out, size, "%c %lu %u %.*s\n", char(dose.state), (unsigned long)dose.at,
                      unsigned(dose.key), int(medicine.textBytes), medicine.text);
}

// ---- The file ---------------------------------------------------------------

constexpr char kMedNames[2][16] USP_FLASH = {"/meds.txt", "/meds-old.txt"};

/** The name of a file, copied from flash into RAM only while it is used. */
struct MedFileName {
  char text[sizeof kMedNames[0]];
  /** @param old true: the older file, false: the newer one. */
  explicit MedFileName(bool old) {
    for (size_t i = 0; i < sizeof text; ++i) text[i] = char(USP_TEXT_BYTE(kMedNames[old], i));
  }
};

/**
 * Add an answer to the file. A full file becomes the old one first.
 *
 * @param text "name|dose" as it is in the list.
 * @return true when the file has the whole line afterwards.
 */
template <class FileSystem>
bool saveAnswer(FileSystem& fs, DoseState state, uint32_t at, uint32_t now, const char* text) {
  // The line end in front keeps this line apart from the rest of a write
  // that was cut off.
  char line[kMedLogLine];
  const int size = USP_SNPRINTF(line, sizeof(line), "\n%c %lu %lu %s|\n", char(state),
                                (unsigned long)at, (unsigned long)now, text);
  if (size <= 0 || size_t(size) >= sizeof(line)) return false;
  const MedFileName name(false);
  auto file = fs.open(name.text, "a");
  if (!file) return false;
  size_t before = file.size();
  if (before + size_t(size) > kMedFileBytes) {
    file.close();
    if (!fs.rename(name.text, MedFileName(true).text)) return false;
    file = fs.open(name.text, "a");
    if (!file) return false;
    before = 0;
  }
  file.write(reinterpret_cast<const uint8_t*>(line), size_t(size));
  file.close();
  // Neither write() nor close() says for sure what reached the flash.
  file = fs.open(name.text, "r");
  if (!file) return false;
  const bool saved = file.size() == before + size_t(size);
  file.close();
  return saved;
}

/** Take one line of the file into `notes`; other lines are left out. */
inline void readAnswer(const char* line, uint32_t now, DoseNotes& notes) {
  const size_t size = strlen(line);
  if (size < 5 || line[size - 1] != '|' || !strchr("TSN", line[0]) || line[1] != ' ') return;
  char* end;
  const uint32_t at = uint32_t(strtoul(line + 2, &end, 10));
  if (*end != ' ' || now - at >= 2 * kMedBackSec) return;
  strtoul(end + 1, &end, 10);
  const char* bar = *end == ' ' ? strchr(end + 1, '|') : nullptr;
  if (bar) notes.answer(at, doseKey(end + 1, size_t(bar - end - 1)), DoseState(line[0]));
}

/** Read the answers of the last days from both files, the older one first. */
template <class FileSystem>
void loadAnswers(FileSystem& fs, uint32_t now, DoseNotes& notes) {
  for (const bool old : {true, false}) {
    const MedFileName name(old);
    if (!fs.exists(name.text)) continue;
    auto file = fs.open(name.text, "r");
    if (!file) continue;
    char line[kMedLogLine];
    size_t used = 0;
    uint8_t part[64];
    for (int got; (got = file.read(part, sizeof(part))) > 0;) {
      for (int i = 0; i < got; ++i) {
        if (part[i] != '\n') {
          if (used < sizeof(line) - 1) line[used++] = char(part[i]);
          continue;
        }
        line[used] = 0;
        used = 0;
        readAnswer(line, now, notes);
      }
    }
    file.close();
  }
}

/** Read up to `size` bytes of a file from byte `from` on; 0 past its end. */
template <class FileSystem>
size_t readMedFile(FileSystem& fs, bool old, size_t from, uint8_t* out, size_t size) {
  const MedFileName name(old);
  if (!fs.exists(name.text)) return 0;
  auto file = fs.open(name.text, "r");
  if (!file) return 0;
  const int got = from < file.size() && file.seek(from) ? file.read(out, size) : 0;
  file.close();
  return got > 0 ? size_t(got) : 0;
}

/** Delete both files. @return true when none of them is left. */
template <class FileSystem>
bool deleteMedFiles(FileSystem& fs) {
  bool gone = true;
  for (const bool old : {false, true}) {
    const MedFileName name(old);
    if (fs.exists(name.text) && !fs.remove(name.text)) gone = false;
  }
  return gone;
}
}  // namespace uspmini
