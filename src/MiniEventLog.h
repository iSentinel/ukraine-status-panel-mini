#pragma once
// The panel's history of events: when the mains power and the alert of the
// chosen place changed, when the home Wi-Fi was lost and came back, and when
// and why the panel itself started.
//
// Off by default ("miniHistory" in the settings). When it is on, the panel
// writes a record of 8 bytes to its own flash:
//   - when a state changed;
//   - when the Wi-Fi was lost for kWifiLossMs, and when it came back;
//   - at the start, and before a restart asked for in the web page;
//   - once an hour without a change ("still the same").
//
// Every record holds the whole state, so one lost record never spoils the
// ones after it. How to read them:
//   - a state holds from its record to the next one, but no longer than
//     kEventHoldSec. After that nothing is known: the panel was off;
//   - nothing is known from the last record before a Start up to that Start,
//     and from a Stop to the next record.
// So time in which the panel saw nothing is "unknown", never "no power".
//
// Two files of at most kEventFileBytes each: when the new one is full it
// takes the place of the old one. With about 50 records a day that is 40 to
// 80 days.
//
// Wear of the flash: at most kEventsPerHour changes are written in an hour.
// Losses of the Wi-Fi have a limit of their own: kWifiLossesKept at once,
// then one in kWifiAgainHours. That is at most 12 records a day in the long
// run. The other losses are only counted, in the next "still the same".
//
// This file has the rules, without the chip (tests/test_event_log.cpp).
// MiniHistory.h connects them to the panel.
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <initializer_list>
#include "MiniAlertState.h"
#include "MiniFlashText.h"   // USP_FLASH, USP_TEXT_BYTE()
#include "MiniSvitlobot.h"   // Mains
#include "RestartWhy.h"
#include "WifiDrops.h"       // WifiLosses

// A build with -D USP_MINI_HISTORY=0 keeps no history and has no card for
// it on the settings page.
#ifndef USP_MINI_HISTORY
#define USP_MINI_HISTORY 1
#endif

// A build with -D USP_MINI_POWER_STATS=0 has no statistics of the mains: no
// card on the settings page and no layout of the Power screen.
// They are counted from the history and shown with the Power screen, so
// they need both.
#ifndef USP_MINI_POWER_STATS
#define USP_MINI_POWER_STATS 1
#endif
#if !USP_MINI_HISTORY || (defined(USP_MINI_POWER) && !USP_MINI_POWER)
#undef USP_MINI_POWER_STATS
#define USP_MINI_POWER_STATS 0
#endif

namespace uspmini {

// Files and limits.
#define USP_EVENT_FILE "/events.bin"
#define USP_EVENT_OLD_FILE "/events-old.bin"
constexpr char kEventNames[2][16] USP_FLASH = {USP_EVENT_FILE, USP_EVENT_OLD_FILE};
constexpr size_t kEventFileBytes = 16384;       // 2048 records in one file
constexpr uint32_t kEventCheckMs = 3600000;     // "still the same" after an hour
constexpr uint32_t kEventHoldSec = 3900;        // 65 minutes: an hour and a delay
constexpr uint32_t kEventUnknownMs = 120000;    // "unknown" must last two minutes
constexpr uint8_t kEventsPerHour = 30;          // changes written in one hour
// A shorter loss of the Wi-Fi is only counted. Measured: a new join that the
// panel starts itself takes 2 to 6 seconds, real losses 10 seconds to 7
// minutes (issues 42, 333 and 436).
constexpr uint32_t kWifiLossMs = 10000;
constexpr uint8_t kWifiLossesKept = 6;
constexpr uint8_t kWifiAgainHours = 4;
// Records that wait for the flash. A start needs two and a restart one more.
// They wait for a few seconds, until the next alert check is done.
constexpr uint8_t kEventsWaiting = 4;

/** The name of a file, copied from flash into RAM only while it is used. */
struct EventFileName {
  char text[sizeof kEventNames[0]];
  /** @param old true: the old file, false: the new one. */
  explicit EventFileName(bool old) {
    for (size_t i = 0; i < sizeof text; ++i) text[i] = char(USP_TEXT_BYTE(kEventNames[old], i));
  }
};

/**
 * Why a record was written. The numbers are in the file: never change them.
 * Every kind but Start holds the whole state, a new one too: an older
 * firmware takes a kind that it does not know for a state.
 */
enum class EventKind : uint8_t {
  Start = 1,    // the panel started; `detail`: eventStart()
  Change = 2,   // the state changed
  // An hour passed, or the history was switched on. `detail`: losses of the
  // Wi-Fi since the last Check that have no records of their own.
  Check = 3,
  Stop = 4,     // nothing is watched from here on: a restart or switched off
  WifiLost = 5, // the Wi-Fi was lost; `detail` is the reason code
  WifiBack = 6  // the panel has an address again
};

// `detail` of a Start: this number and the RestartWhy. Up to version 0.6.2
// the panel wrote only 0: restart, 1: power on, 2: restart after a fault.
constexpr uint8_t kEventStartWhy = 16;
constexpr uint8_t eventStart(RestartWhy why) { return uint8_t(kEventStartWhy + uint8_t(why)); }

/** What tells the panel about the mains. */
enum class MainsSource : uint8_t { None = 0, Shelly = 1, Ping = 2, Panel = 3 };

/** The state in a record: mains, alert and source, two bits each. */
struct EventState {
  Mains mains = Mains::Unknown;
  // Only Unknown, Clear and Active; StaleActive counts as Unknown.
  Alert alert = Alert::Unknown;
  MainsSource source = MainsSource::None;

  uint8_t packed() const {
    return uint8_t(uint8_t(mains) | uint8_t(alert) << 2 | uint8_t(source) << 4);
  }
};

/** One record of the file. All numbers have the low byte first. */
struct EventRecord {
  uint32_t at;      // Unix time, seconds
  uint8_t kind;     // EventKind
  uint8_t state;    // EventState::packed()
  uint8_t detail;   // depends on the kind, otherwise 0
  uint8_t check;    // eventCheck() of the seven bytes before it
};
static_assert(sizeof(EventRecord) == 8, "a record of the file has 8 bytes");

/** Check byte of a record: CRC-8 (polynomial 0x07, start 0xFF). */
inline uint8_t eventCheck(const EventRecord& record) {
  const uint8_t* bytes = reinterpret_cast<const uint8_t*>(&record);
  uint8_t crc = 0xFF;
  for (size_t i = 0; i < offsetof(EventRecord, check); ++i) {
    crc ^= bytes[i];
    for (int bit = 0; bit < 8; ++bit)
      crc = uint8_t(crc & 0x80 ? crc << 1 ^ 0x07 : crc << 1);
  }
  return crc;
}

/**
 * Decides when a record is due and keeps the records that are not in the
 * file yet. note() is called on every pass of the main loop.
 */
class EventLog {
 public:
  /**
   * The state as it is now.
   *
   * @param now   millis().
   * @param epoch Unix time; 0 while the clock is not sure. Nothing is
   *              written then: a record without the right time is useless.
   * @param start why the panel started.
   */
  void note(uint32_t now, uint32_t epoch, const EventState& state, RestartWhy start) {
    if (!epoch) return;
    if (!watching_) {
      begin(now, epoch, state.packed(), start);
      return;
    }
    const uint8_t packed = settled(now, state);
    if (uint32_t(now - hourAt_) >= kEventCheckMs) {
      hourAt_ = now;
      changes_ = 0;
      if (wifiLeft_ < kWifiLossesKept && ++wifiHours_ >= kWifiAgainHours) {
        wifiHours_ = 0;
        ++wifiLeft_;
      }
      add(epoch, EventKind::Check, packed, wifiCounted_);
      wifiCounted_ = 0;
    } else if (packed != written_ && changes_ < kEventsPerHour) {
      // Past the limit of the hour nothing is written; the next Check has
      // the right state again.
      ++changes_;
      add(epoch, EventKind::Change, packed);
    }
  }

  /**
   * The losses of the Wi-Fi; called after note() with the same times.
   *
   * A record is added only while no other one waits. So it is always the
   * oldest, and when the list gets full it goes first: a loss never takes
   * the place of an alert, a power change or a start.
   */
  void noteWifi(uint32_t now, uint32_t epoch, const WifiLosses& wifi) {
    if (!watching_) return;
    if (!wifiSeen_) {   // losses before the first record are not known
      wifiSeen_ = true;
      wifiEnded_ = wifi.ended;
    }
    // The end of the written loss is noted at once, also while it cannot be
    // written: `wifi` has only the last loss, and the next one replaces it.
    if (wifiLost_ && !wifiOver_ && wifi.ended != wifiEnded_) {
      wifiOver_ = wifi.ended - wifiEnded_ == 1;
      wifiOverAt_ = wifi.at + wifi.ms;
      wifiLost_ = wifiOver_;   // more than one ended: its end is not known
      ++wifiEnded_;
    }
    if (!epoch || count_) return;
    const uint32_t ended = wifi.ended - wifiEnded_;
    if (wifiLost_) {
      if (!wifiOver_) return;   // it still goes on
      addWifi(now, epoch, wifiOverAt_, EventKind::WifiBack, 0);
      wifiLost_ = wifiOver_ = false;
    } else if (ended) {
      // It began and ended since the last call, or it was too short before.
      wifiLost_ = wifiOver_ = wifi.ms >= kWifiLossMs && wifiLeft_;
      wifiOverAt_ = wifi.at + wifi.ms;
      if (wifiLost_) lostWifi(now, epoch, wifi.at, wifi.reason);
      countWifi(wifiLost_ ? ended - 1 : ended);
      wifiEnded_ = wifi.ended;
    } else if (wifi.down && uint32_t(now - wifi.downAt) >= kWifiLossMs && wifiLeft_) {
      wifiLost_ = true;
      lostWifi(now, epoch, wifi.downAt, wifi.downReason);
    }
  }

  /** The panel restarts, or the history is switched off. */
  void stop(uint32_t epoch) {
    if (watching_ && epoch) add(epoch, EventKind::Stop, written_);
    watching_ = false;
  }

  /** Forget everything that is not in the file yet (history deleted). */
  void clear() {
    count_ = 0;
    watching_ = false;
  }

  /** Records that wait to be written, the oldest first. */
  const EventRecord* waiting() const { return records_; }
  uint8_t waitingCount() const { return count_; }
  /** The oldest `count` of the waiting records are in the file now. */
  void saved(uint8_t count) {
    count_ -= count;
    for (uint8_t i = 0; i < count_; ++i) records_[i] = records_[i + count];
  }

 private:
  // The first record after a start, or after the history was switched on.
  void begin(uint32_t now, uint32_t epoch, uint8_t packed, RestartWhy start) {
    if (!started_) {
      // The start itself was `now` milliseconds ago.
      add(epoch - now / 1000u, EventKind::Start, 0, eventStart(start));
      started_ = true;
    }
    add(epoch, EventKind::Check, packed);
    watching_ = true;
    waitsUnknown_ = false;
    wifiSeen_ = wifiLost_ = wifiOver_ = false;
    wifiCounted_ = 0;
    hourAt_ = now;
    changes_ = 0;
  }

  // The first of two records of a loss.
  void lostWifi(uint32_t now, uint32_t epoch, uint32_t at, uint8_t reason) {
    --wifiLeft_;
    addWifi(now, epoch, at, EventKind::WifiLost, reason);
  }

  // A record of something that happened at `at`, in millis(). Its time is
  // never before the record in front of it, so the file stays in order. The
  // state is the one of that record: what changed since has its own record.
  void addWifi(uint32_t now, uint32_t epoch, uint32_t at, EventKind kind, uint8_t reason) {
    uint32_t when = epoch - uint32_t(now - at) / 1000u;
    if (when < writtenAt_) when = writtenAt_ < epoch ? writtenAt_ : epoch;
    add(when, kind, written_, reason);
  }

  // Losses without records of their own.
  void countWifi(uint32_t losses) {
    wifiCounted_ = losses < uint32_t(255 - wifiCounted_) ? uint8_t(wifiCounted_ + losses) : 255;
  }

  // The state to write. One lost answer is no event: a part of the state
  // that became "unknown" keeps its old value for kEventUnknownMs.
  uint8_t settled(uint32_t now, EventState state) {
    const Mains mains = Mains(written_ & 3);
    const Alert alert = Alert(written_ >> 2 & 3);
    const bool mainsLost = state.mains == Mains::Unknown && mains != Mains::Unknown;
    const bool alertLost = state.alert == Alert::Unknown && alert != Alert::Unknown;
    if (!mainsLost && !alertLost) {
      waitsUnknown_ = false;
      return state.packed();
    }
    if (!waitsUnknown_) {
      waitsUnknown_ = true;
      unknownAt_ = now;
    }
    if (uint32_t(now - unknownAt_) < kEventUnknownMs) {
      if (mainsLost) state.mains = mains;
      if (alertLost) state.alert = alert;
    }
    return state.packed();
  }

  // When the file cannot be written for long, the oldest record is lost.
  void add(uint32_t epoch, EventKind kind, uint8_t packed, uint8_t detail = 0) {
    if (count_ == kEventsWaiting) saved(1);
    EventRecord& record = records_[count_++];
    record = {epoch, uint8_t(kind), packed, detail, 0};
    record.check = eventCheck(record);
    written_ = packed;
    writtenAt_ = epoch;
  }

  EventRecord records_[kEventsWaiting];
  uint32_t hourAt_ = 0;       // millis() of the last Check
  uint32_t unknownAt_ = 0;    // millis() when a state was lost
  uint32_t writtenAt_ = 0;    // time of the last record, Unix seconds
  uint32_t wifiEnded_ = 0;    // WifiLosses::ended that is dealt with
  uint32_t wifiOverAt_ = 0;   // millis() at the end of the written loss
  uint8_t wifiLeft_ = kWifiLossesKept;  // losses that may still be written
  uint8_t wifiHours_ = 0;     // hours since wifiLeft_ grew
  uint8_t wifiCounted_ = 0;   // losses for the next Check
  uint8_t count_ = 0;         // records in records_
  uint8_t changes_ = 0;       // changes written in this hour
  uint8_t written_ = 0;       // the state of the last record
  bool started_ = false;      // the Start of this run was written
  bool watching_ = false;     // records are being written
  bool waitsUnknown_ = false; // a state was lost less than two minutes ago
  bool wifiSeen_ = false;     // wifiEnded_ is valid
  bool wifiLost_ = false;     // the last loss was written, its end was not
  bool wifiOver_ = false;     // that loss is over, wifiOverAt_ is valid
};

/**
 * Looks for records at the end of the newer file.
 *
 * @return how many of `records`, the oldest first, are the last ones of the
 *         file; -1 when the file is there but cannot be read.
 */
template <class FileSystem>
int storedEvents(FileSystem& fs, const EventRecord* records, uint8_t count) {
  const EventFileName name(false);
  if (!fs.exists(name.text)) return 0;
  auto file = fs.open(name.text, "r");
  if (!file) return -1;
  const size_t whole = file.size() / sizeof(EventRecord);
  EventRecord tail[kEventsWaiting];
  if (count > kEventsWaiting) count = kEventsWaiting;
  if (count > whole) count = uint8_t(whole);
  const size_t bytes = count * sizeof(EventRecord);
  const bool read = !count || (file.seek((whole - count) * sizeof(EventRecord)) &&
                               size_t(file.read(reinterpret_cast<uint8_t*>(tail), bytes)) == bytes);
  file.close();
  if (!read) return -1;
  while (count && memcmp(tail, records, count * sizeof(EventRecord))) {
    --count;
    for (uint8_t i = 0; i < count; ++i) tail[i] = tail[i + 1];
  }
  return count;
}

/**
 * Adds `count` records to the file. A full file, or one that does not end
 * with a whole record, becomes the old file first.
 *
 * Neither write() nor close() says for sure what reached the flash, so the
 * file is read before and after the write. Records that an earlier try left
 * there are not written again.
 *
 * @param moved set to true when the old file was replaced: its records are
 *              gone, also when nothing new was saved.
 * @return how many of the records, the oldest first, were seen in the file.
 *         The others may be tried again at any time. Two real records with
 *         exactly the same bytes (same second, kind and state) look like
 *         such a try, so the second one is left out; it tells nothing new.
 */
template <class FileSystem>
uint8_t saveEvents(FileSystem& fs, const EventRecord* records, uint8_t count,
                   bool* moved = nullptr) {
  const int found = storedEvents(fs, records, count);
  if (found < 0) return 0;   // not known: a write now could double a record
  const uint8_t kept = uint8_t(found);
  if (kept == count) return count;
  records += kept;
  count -= kept;
  const size_t bytes = count * sizeof(EventRecord);
  const EventFileName name(false);
  auto file = fs.open(name.text, "a");
  if (!file) return kept;
  const size_t size = file.size();
  if (size + bytes > kEventFileBytes || size % sizeof(EventRecord)) {
    file.close();
    // rename() replaces the old file in one step.
    if (!fs.rename(name.text, EventFileName(true).text)) return kept;
    if (moved) *moved = true;
    file = fs.open(name.text, "a");
    if (!file) return kept;
  }
  file.write(reinterpret_cast<const uint8_t*>(records), bytes);
  file.close();
  const int added = storedEvents(fs, records, count);
  return added > 0 ? uint8_t(kept + added) : kept;
}

/**
 * Reads a part of one file, whole records only.
 *
 * @param old  true: the old file, false: the new one.
 * @param from number of the first record to read, counted from 0.
 * @return bytes put into `out`; 0 past the end and without a file.
 */
template <class FileSystem>
size_t readEvents(FileSystem& fs, bool old, uint32_t from, uint8_t* out, size_t size) {
  if (from >= kEventFileBytes / sizeof(EventRecord)) return 0;
  auto file = fs.open(EventFileName(old).text, "r");
  if (!file) return 0;
  const size_t start = from * sizeof(EventRecord);
  size_t got = 0;
  if (start < file.size() && file.seek(start)) {
    const int count = file.read(out, size - size % sizeof(EventRecord));
    if (count > 0) got = size_t(count) - size_t(count) % sizeof(EventRecord);
  }
  file.close();
  return got;
}

/**
 * Deletes both files.
 *
 * @return true when none of them is left.
 */
template <class FileSystem>
bool deleteEvents(FileSystem& fs) {
  bool gone = true;
  for (const bool old : {false, true}) {
    const EventFileName name(old);
    if (fs.exists(name.text) && !fs.remove(name.text)) gone = false;
  }
  return gone;
}

}  // namespace uspmini
