// MiniOwnScreen.h - screens the owner builds in the web page (F11).
//
// A panel has up to two of them. One is a name and up to six rows, from the
// top to the bottom. A row shows one thing: a text, the time, the date, the
// temperature outside, a value from the home server, the days left to a
// date, the Wi-Fi signal or the age of some data. The web page writes a screen as one short text, and the panel only
// checks and draws it: no scripts and no addresses. The text takes memory
// only on a panel whose owner has built the screen.
//
//     Дім|c31|d12|w20Надворі|n1420270101До Нового року
//
// The parts between "|" are the name (may be empty) and the rows. A row is
//   one letter   what it shows (kOwnKinds),
//   one digit    its size: 1 small, 2 medium, 3 large,
//   one digit    its colour: 0 usual, 1 blue, 2 grey, 3 green, 4 yellow, 5 red,
//   "n" only     the date as YYYYMMDD,
//   a text       shown before the value; it may be empty (not in a text row).
// The letters: t text, c clock, d date, w temperature of the weather place,
// 1 to 4 a value from the home server, n days to a date, r the Wi-Fi signal
// ("radio"), and how long ago good data last came: A alerts, W weather,
// S Shelly. These four show only what the panel knows already: they start no
// request. Firmware 0.7.0 and older refuses a list with one of them.
//
// Rows stand one under another in the middle of the screen, between the
// title and the alert footer, so nothing can cover the footer. A screen
// whose rows are too high for that place is refused.
//
// Tested on a computer (tests/test_own_screen.cpp).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include "MiniFlashText.h"   // USP_KEY()
#include "MiniJsonText.h"
#include "MiniScreenOrder.h"   // replaceScreens()
#include "MiniSettingsIntegrity.h"   // checkedText()

namespace uspmini {

constexpr uint8_t kOwnScreens = 2;    // Page::Own1 and Page::Own2
constexpr size_t kOwnBytes = 129;     // the text of one screen and its end
constexpr size_t kOwnTextBytes = 49;  // the text of one row and its end
constexpr uint8_t kOwnRows = 6;
constexpr int kOwnTop = 28;           // the rows stand between these lines
constexpr int kOwnBottom = 196;

/** One screen as it is saved. Whether it is on and its place are kept with
 *  the other screens (ClockSettings::miniScreens, miniScreenOrder). */
struct OwnScreen {
  String layout;     // "" while the owner has not built it
};

/** The bit of an own screen: 0 is Own1, 1 is Own2. */
constexpr ScreenMask ownBit(unsigned index) { return kOwn1PageMask << index; }

/** One row, read from the text. */
struct OwnRow {
  char kind;
  uint8_t size;
  uint8_t color;
  uint16_t year;       // "n" only: the date
  uint8_t month, day;
  char text[kOwnTextBytes];
};

/** Points a row takes from top to bottom. */
inline int ownRowHeight(const OwnRow& row) {
  if (row.size == 3) return row.kind == 'c' && !row.text[0] ? 72 : 52;
  return row.size == 2 ? 36 : 26;
}

/** Days in a month. */
inline unsigned ownMonthDays(unsigned year, unsigned month) {
  if (month == 2) return year % 4 ? 28 : 29;   // years 2024 to 2099 only
  return month == 4 || month == 6 || month == 9 || month == 11 ? 30 : 31;
}

/** Read "YYYYMMDD" at `text` into `row`; false when it is not a date. */
inline bool readOwnDate(const char* text, OwnRow& row) {
  unsigned value = 0;
  for (int i = 0; i < 8; ++i) {
    if (text[i] < '0' || text[i] > '9') return false;   // also at the end of the text
    value = value * 10 + unsigned(text[i] - '0');
  }
  const unsigned year = value / 10000, month = value / 100 % 100, day = value % 100;
  if (year < 2024 || year > 2099 || !month || month > 12 || !day ||
      day > ownMonthDays(year, month)) return false;
  row.year = uint16_t(year);
  row.month = uint8_t(month);
  row.day = uint8_t(day);
  return true;
}

/** A digit from `min` to `max` as a number; false for anything else. */
inline bool readOwnDigit(char c, char min, char max, uint8_t& out) {
  out = uint8_t(c - '0');
  return c >= min && c <= max;
}

/** True for a row with the age of the data of one source. */
inline bool ownAgeKind(char c) { return c == 'A' || c == 'W' || c == 'S'; }

inline bool ownKind(char c) {
  return c == 't' || c == 'c' || c == 'd' || c == 'w' || c == 'n' || c == 'r' ||
         (c >= '1' && c <= '4') || ownAgeKind(c);
}

/**
 * Read the row after the next "|" of `at` and move `at` to its end.
 *
 * @return false when there is no more row, or it is wrong; `at` is then
 *         at the end of the text only in the first case.
 */
inline bool nextOwnRow(const char*& at, OwnRow& row) {
  while (*at && *at != '|') ++at;
  if (!*at) return false;
  const char* from = at + 1;
  row.kind = from[0];
  if (!ownKind(row.kind) || !readOwnDigit(from[1], '1', '3', row.size) ||
      !readOwnDigit(from[2], '0', '5', row.color)) return false;
  from += 3;
  if (row.kind == 'n') {
    if (!readOwnDate(from, row)) return false;
    from += 8;
  }
  size_t length = 0;
  while (from[length] && from[length] != '|') ++length;
  if (length >= kOwnTextBytes || (row.kind == 't' && !length)) return false;
  memcpy(row.text, from, length);
  row.text[length] = 0;
  at = from + length;
  return true;
}

/** Bytes of the name at the start of `layout`. */
inline size_t ownTitleLength(const char* layout) {
  size_t length = 0;
  while (layout[length] && layout[length] != '|') ++length;
  return length;
}

/** Height of all rows of `layout`, or -1 when something in it is wrong. */
inline int ownHeight(const char* layout) {
  OwnRow row;
  int height = 0;
  for (unsigned count = 1; nextOwnRow(layout, row); ++count) {
    if (count > kOwnRows) return -1;
    height += ownRowHeight(row);
  }
  return *layout ? -1 : height;
}

/** True for a text the panel can show: known rows that fit. "" is one too. */
inline bool validOwnLayout(const char* layout) {
  if (!*layout) return true;
  if (ownTitleLength(layout) >= kOwnTextBytes) return false;
  const int height = ownHeight(layout);
  return height > 0 && height <= kOwnBottom - kOwnTop;
}

/** True when `layout` has a row of a kind from `first` to `last`. */
inline bool ownHasKind(const char* layout, char first, char last) {
  OwnRow row;
  while (nextOwnRow(layout, row))
    if (row.kind >= first && row.kind <= last) return true;
  return false;
}

/** Number of the day, for differences between dates. */
inline long ownDayNumber(long year, int month, int day) {
  // Counted from March, so that the leap day is the last day of a year.
  if (month < 3) { month += 12; --year; }
  return year * 365 + year / 4 - year / 100 + year / 400 + (153 * (month - 3) + 2) / 5 + day;
}

/** Days from `now` to the date of `row`: 0 today, below zero after it. */
inline long ownDaysLeft(const OwnRow& row, const tm& now) {
  return ownDayNumber(row.year, row.month, row.day) -
         ownDayNumber(now.tm_year + 1900L, now.tm_mon + 1, now.tm_mday);
}

// The JSON form, "miniOwn" of the settings, one object for each screen:
//   [{"on":true,"at":16,"layout":"Дім|c31"},{"on":false,"at":17,"layout":""}]
// at: the place in the list of the screens 0 to 17. The other sixteen fill
// the places left free, in their own order.
constexpr uint8_t kOwnPlaces = kNumberedIds + kOwnScreens;

/** True when `v` is a complete and correct list. */
inline bool validOwnScreens(JsonVariantConst v) {
  const JsonArrayConst list = v.as<JsonArrayConst>();
  if (list.size() != kOwnScreens) return false;
  int before = -1;
  for (JsonVariantConst one : list) {
    const JsonVariantConst at = one[USP_KEY("at")], layout = one[USP_KEY("layout")];
    if (!one[USP_KEY("on")].is<bool>() || !at.is<int>()) return false;
    const int place = at.as<int>();
    if (place < 0 || place >= int(kOwnPlaces) || place == before) return false;
    before = place;
    const auto text = layout.as<JsonString>();
    if (!text.c_str() || text.size() >= kOwnBytes || !validUtf8Text(text.c_str(), text.size()) ||
        !validOwnLayout(text.c_str())) return false;
  }
  return true;
}

/** Put Own1 and Own2 at the places `first` and `second`. */
inline void placeOwnScreens(ScreenOrder& order, uint8_t first, uint8_t second) {
  uint8_t ids[kOwnPlaces];
  unsigned count = 0;
  const auto fill = [&] {
    while (count == first || count == second) {
      ids[count] = uint8_t(count == first ? Page::Own1 : Page::Own2);
      ++count;
    }
  };
  for (uint8_t id : order.ids) {
    if (id >= kNumberedIds) continue;
    fill();
    ids[count++] = id;
  }
  fill();
  replaceScreens(order, kOwnPlaces, ids);
}

/** The place of a screen among the screens 0 to 17. */
inline uint8_t ownPlace(const ScreenOrder& order, Page page) {
  uint8_t place = 0;
  for (uint8_t id : order.ids) {
    if (id == uint8_t(page)) break;
    if (id < kOwnPlaces) ++place;
  }
  return place;
}

/** Take a list that validOwnScreens() has accepted; false when there is no
 *  memory for a text. */
inline bool readOwnScreens(JsonVariantConst v, OwnScreen (&screens)[kOwnScreens],
                           ScreenOrder& order, ScreenMask& on) {
  for (unsigned i = 0; i < kOwnScreens; ++i) {
    const JsonVariantConst one = v[i];
    on = one[USP_KEY("on")].as<bool>() ? on | ownBit(i) : on & ~ownBit(i);
    const auto text = one[USP_KEY("layout")].as<JsonString>();
    if (!checkedText(screens[i].layout, text.c_str(), text.size())) return false;
  }
  placeOwnScreens(order, v[0][USP_KEY("at")].as<uint8_t>(), v[1][USP_KEY("at")].as<uint8_t>());
  return true;
}

inline void writeOwnScreens(JsonArray list, const OwnScreen (&screens)[kOwnScreens],
                            const ScreenOrder& order, ScreenMask on) {
  for (unsigned i = 0; i < kOwnScreens; ++i) {
    const JsonObject one = list.add<JsonObject>();
    one[USP_KEY("on")] = (on & ownBit(i)) != 0;
    one[USP_KEY("at")] = ownPlace(order, i ? Page::Own2 : Page::Own1);
    one[USP_KEY("layout")] = screens[i].layout;
  }
}

}  // namespace uspmini
