#pragma once
// Tables and matches of the sports screen: Formula 1 results and standings,
// football matches and a league table (docs/SPORTS.md). All of it is off in
// a new panel; the race calendar has its own file (MiniSports.h).
//
// As with the calendar, a job on GitHub asks the sports services
// (tools/sports_tables.py) and writes small files, one for Formula 1 and
// one for each football competition. The panel downloads only the files of
// the views the owner chose:
//   f1-tables.json
//     {"v":1,"t":1800000000,
//      "race":{"n":"Abu Dhabi GP","rows":[["Verstappen","1:26:07.469"],
//                                         ["Piastri","+12.594"]]},
//      "drivers":{"n":"2026","rows":[["Norris","423"]]},
//      "teams":{"n":"2026","rows":[["McLaren","833"]]}}
//   football-ucl.json
//     {"v":1,"t":1800000000,
//      "table":{"n":"2026/27","rows":[["Arsenal","18"]]},
//      "m":[[1799990000,"Shakhtar","Milan",2,1],[1800090000,"Real","PSG"]]}
// "t" is the Unix time the file was made. A table has a title and up to
// five rows, each with a name and a value written as text. A match has its
// planned start (Unix seconds, UTC), the home and the away team and, once
// it is over, the goals of both.
//
// The panel never says that a match is going on: the files have no live
// scores.
//
// Plain C++ without the chip: tested on a computer
// (tests/test_sports_tables.cpp).
#include <ArduinoJson.h>
#include <memory>
#include <new>
#include <utility>
#include <stdint.h>
#include <string.h>
#include "MiniEvents.h"     // USP_MINI_EVENTS
#include "MiniFlashText.h"  // USP_KEY(), USP_SNPRINTF()
#include "MiniMeds.h"       // USP_MINI_MEDS
#include "MiniSports.h"

namespace uspmini {

// ---- What the owner chooses -------------------------------------------------

/**
 * The views of the sports screen. The value is the number of the view's bit
 * in the setting "miniSports": {"views": ...}. Each time the screen comes,
 * it shows the next chosen view. Events and Meds are the owner's own ones
 * (MiniEvents.h, MiniMeds.h); they need no file.
 */
enum class SportsView : uint8_t { Calendar, Race, Drivers, Teams, Matches, League, Events,
                                  Meds };
constexpr uint8_t kSportsViewCount = 8;
constexpr uint8_t kSportsViewsAll = (1u << kSportsViewCount) - 1;
constexpr uint8_t kSportsViewsDefault = 1;   // the race calendar, as before
constexpr uint8_t sportsViewBit(SportsView view) { return uint8_t(1u << uint8_t(view)); }
constexpr uint8_t kSportsF1Views = sportsViewBit(SportsView::Race) |
    sportsViewBit(SportsView::Drivers) | sportsViewBit(SportsView::Teams);
constexpr uint8_t kSportsFootballViews =
    sportsViewBit(SportsView::Matches) | sportsViewBit(SportsView::League);

/** Football competitions, in the order of the setting "football". */
enum class Football : uint8_t { ChampionsLeague, UkraineInEurope, EuropaLeague,
                                ConferenceLeague, PremierLeague, Bundesliga };
constexpr uint8_t kFootballCount = 6;
// The end of the file name of each: "football-<key>.json".
constexpr char kFootballKeys[kFootballCount][5] USP_FLASH = {
    "ucl", "ua", "uel", "uecl", "pl", "bl1"};

inline bool validSportsViews(int views) { return views >= 1 && views <= kSportsViewsAll; }
/** Minutes a reminder comes before a race or a match; 0: no reminders. */
inline bool validSportsRemind(int minutes) {
  return minutes == 0 || minutes == 15 || minutes == 30 || minutes == 60;
}
inline bool validFootball(int football) { return football >= 0 && football < kFootballCount; }

/**
 * The chosen views that can be shown. The matches of the Ukrainian clubs
 * come from several competitions, so they have no table of their own; when
 * only that table was chosen, the matches are shown.
 */
inline uint8_t shownSportsViews(uint8_t views, uint8_t football) {
  views &= kSportsViewsAll;
#if !USP_MINI_EVENTS
  views &= uint8_t(~sportsViewBit(SportsView::Events));
#endif
#if !USP_MINI_MEDS
  views &= uint8_t(~sportsViewBit(SportsView::Meds));
#endif
  const uint8_t league = sportsViewBit(SportsView::League);
  if (football == uint8_t(Football::UkraineInEurope) && (views & league))
    views = uint8_t((views & ~league) | sportsViewBit(SportsView::Matches));
  return views ? views : kSportsViewsDefault;
}

/**
 * Chooses the view of the sports screen. Every time the screen comes, and
 * after each full turn while it stays (it is the only screen, or it is
 * pinned), the next chosen view is shown.
 */
class SportsTurns {
 public:
  /**
   * @param now    millis().
   * @param shown  true while the sports screen is on the panel.
   * @param turnMs how long one screen stays in the rotation.
   * @param views  the views to show (shownSportsViews()), not 0.
   */
  SportsView update(uint32_t now, bool shown, uint32_t turnMs, uint8_t views) {
    if (!shown) {
      shown_ = false;
      return SportsView(view_);
    }
    const bool gone = !(views & (1u << view_));   // the owner switched it off
    if (!shown_ || gone || uint32_t(now - since_) >= turnMs) {
      next(views);
      since_ = now;
    }
    shown_ = true;
    return SportsView(view_);
  }

 private:
  void next(uint8_t views) {
    for (uint8_t step = 0; step < kSportsViewCount; ++step) {
      view_ = uint8_t((view_ + 1) % kSportsViewCount);
      if (views & (1u << view_)) return;
    }
  }
  uint32_t since_ = 0;
  uint8_t view_ = kSportsViewCount - 1;   // so the first view shown is the first chosen
  bool shown_ = false;
};

// ---- The files ----------------------------------------------------------------

/** The files of the sports screen; each is asked on its own. */
enum class SportsFile : uint8_t { Calendar, F1, Football };
constexpr int kSportsFileCount = 3;
// Football results change on a match evening: ask twice as often.
constexpr uint32_t kFootballPollMs = kSportsPollMs / 2;
// The files' content was given up because two alert checks in a row were
// short of memory: they are asked again so much later. Long enough that they
// do not take the memory of the alert checks again and again.
constexpr uint32_t kSportsYieldMs = 30UL * 60 * 1000;

/** The files needed for `views`, one bit for each SportsFile. */
inline uint8_t sportsFiles(uint8_t views) {
  return uint8_t((views & sportsViewBit(SportsView::Calendar) ? 1 : 0) |
                 (views & kSportsF1Views ? 2 : 0) | (views & kSportsFootballViews ? 4 : 0));
}

// Room for the longest address, "football-uecl.json" at the end.
constexpr size_t kSportsUrlBytes = sizeof(USP_SPORTS_BASE) + 20;
static_assert(kSportsUrlBytes <= 160, "the address of the sports files is too long");

/** Write the address of the tables of `file` into `out`. */
inline void sportsTablesUrl(SportsFile file, uint8_t football, char (&out)[kSportsUrlBytes]) {
  if (file == SportsFile::F1) {
    USP_SNPRINTF(out, sizeof(out), USP_SPORTS_BASE "%s-tables.json", "f1");
    return;
  }
  const char* saved = kFootballKeys[football < kFootballCount ? football : 0];   // in flash
  char key[sizeof(kFootballKeys[0])];
  for (size_t i = 0; i < sizeof(key); ++i) key[i] = char(USP_TEXT_BYTE(saved, i));
  USP_SNPRINTF(out, sizeof(out), USP_SPORTS_BASE "football-%s.json", key);
}

constexpr int kTableRows = 5;          // rows of one table, as many as fit
constexpr int kTableTitleBytes = 25;   // up to 24 letters and the end mark
constexpr int kTableNameBytes = 17;    // "Aston Martin", up to 16 letters
constexpr int kTableValueBytes = 13;   // "1:26:07.469", up to 12 letters
constexpr int kMatchRows = 4;          // matches on one screen
constexpr int kTeamBytes = 13;         // "Dynamo Kyiv", up to 12 letters
constexpr int kMaxGoals = 99;

/** One table: its title and its rows, the first place first. */
struct SportsTable {
  char title[kTableTitleBytes] = "";
  uint8_t count = 0;   // rows in use, 0..5
  struct Row {
    char name[kTableNameBytes] = "";
    char value[kTableValueBytes] = "";
  } rows[kTableRows];
};

/** What the panel keeps from f1-tables.json. */
struct F1Tables {
  uint32_t at = 0;     // when the file was made
  SportsTable race, drivers, teams;
};

/** One football match. */
struct FootballMatch {
  uint32_t start = 0;  // planned start, Unix seconds
  char home[kTeamBytes] = "", away[kTeamBytes] = "";
  bool over = false;   // true: `goals` is the result
  uint8_t goals[2] = {};
};

/** What the panel keeps from a football file. */
struct FootballBoard {
  uint32_t at = 0;     // when the file was made
  SportsTable table;   // no rows for the Ukrainian clubs in Europe
  uint8_t count = 0;   // matches in use, 0..4
  FootballMatch matches[kMatchRows];
};

/**
 * Copy a text that the screen can show: 1 to N-1 plain Latin letters,
 * digits and signs. False, and `out` unchanged, for anything else.
 */
template <size_t N>
bool readSportsText(char (&out)[N], JsonVariantConst value) {
  const char* text = value.as<const char*>();
  if (!text || !text[0]) return false;
  size_t length = 0;
  for (; text[length]; ++length)
    if (length >= N - 1 || text[length] < 0x20 || text[length] > 0x7E) return false;
  memcpy(out, text, length + 1);
  return true;
}

/** Read one table into the empty `out`; false when anything in it is wrong. */
inline bool readSportsTable(JsonVariantConst item, SportsTable& out) {
  const JsonArrayConst rows = item[USP_KEY("rows")].as<JsonArrayConst>();
  if (rows.isNull() || rows.size() > size_t(kTableRows)) return false;
  if (!readSportsText(out.title, item[USP_KEY("n")])) return false;
  for (JsonVariantConst row : rows) {
    SportsTable::Row& next = out.rows[out.count];
    if (row.size() != 2 || !readSportsText(next.name, row[0]) ||
        !readSportsText(next.value, row[1])) return false;
    ++out.count;
  }
  return true;
}

/**
 * Read one match, [start, home, away] or [start, home, away, goals, goals].
 * The start is at most 400 days from `fileAt`, as for a race.
 */
inline bool readFootballMatch(JsonVariantConst item, uint32_t fileAt, FootballMatch& out) {
  const size_t size = item.size();
  const JsonVariantConst start = item[0];
  if ((size != 3 && size != 5) || !start.is<uint32_t>()) return false;
  out.start = start.as<uint32_t>();
  const uint32_t distance = out.start > fileAt ? out.start - fileAt : fileAt - out.start;
  if (!out.start || distance >= uint32_t(kSportsSpanSec)) return false;
  if (!readSportsText(out.home, item[1]) || !readSportsText(out.away, item[2])) return false;
  out.over = size == 5;
  for (int side = 0; out.over && side < 2; ++side) {
    const JsonVariantConst goals = item[3 + side];
    if (!goals.is<uint8_t>() || goals.as<uint8_t>() > kMaxGoals) return false;
    out.goals[side] = goals.as<uint8_t>();
  }
  return true;
}

/**
 * Read the format and the time of a file: version 1, made not later than
 * tomorrow by the panel's clock (`now`). Returns 0 for any other file.
 */
inline uint32_t sportsFileTime(JsonVariantConst root, int64_t now) {
  const JsonVariantConst version = root[USP_KEY("v")], made = root[USP_KEY("t")];
  if (!version.is<int>() || version.as<int>() != 1 || !made.is<uint32_t>()) return 0;
  const uint32_t at = made.as<uint32_t>();
  return int64_t(at) > now + 86400 ? 0 : at;
}

/**
 * Read f1-tables.json into the empty `out`. False when anything is wrong;
 * the caller then throws `out` away and keeps the tables it had.
 */
inline bool parseF1Tables(JsonVariantConst root, int64_t now, F1Tables& out) {
  out.at = sportsFileTime(root, now);
  return out.at && readSportsTable(root[USP_KEY("race")], out.race) &&
         readSportsTable(root[USP_KEY("drivers")], out.drivers) &&
         readSportsTable(root[USP_KEY("teams")], out.teams);
}

/** Read a football file into the empty `out`, by the same rule. The matches
 *  must be in the order they start. */
inline bool parseFootball(JsonVariantConst root, int64_t now, FootballBoard& out) {
  out.at = sportsFileTime(root, now);
  const JsonArrayConst matches = root[USP_KEY("m")].as<JsonArrayConst>();
  if (!out.at || !readSportsTable(root[USP_KEY("table")], out.table)) return false;
  if (matches.isNull() || matches.size() > size_t(kMatchRows)) return false;
  for (JsonVariantConst item : matches) {
    if (!readFootballMatch(item, out.at, out.matches[out.count])) return false;
    if (out.count && out.matches[out.count].start < out.matches[out.count - 1].start)
      return false;
    ++out.count;
  }
  return true;
}
/**
 * Take over a downloaded file: `parse` reads it into new memory, which then
 * replaces the old data whole.
 *
 * @return false, and the old data is kept, for a file that is not good or
 *         when there is no memory for the new data.
 */
template <class Data>
bool takeSportsFile(JsonVariantConst root, int64_t now,
                    bool (*parse)(JsonVariantConst, int64_t, Data&),
                    std::unique_ptr<Data>& kept) {
  std::unique_ptr<Data> next(new (std::nothrow) Data);
  if (!next || !parse(root, now, *next)) return false;
  kept = std::move(next);
  return true;
}

}  // namespace uspmini
