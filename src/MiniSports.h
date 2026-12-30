#pragma once
// Sports screen: the next Formula 1 weekend (optional, off by default;
// docs/SPORTS.md).
//
// The panel does not ask the sports service itself: a job on GitHub reads
// the season calendar (tools/sports_events.py) and writes one small file,
// and the panel downloads that file about every six hours. The file:
//   {"v":1,"t":1797260000,"f1":[{"r":1,"n":"Australian GP",
//    "s":[["fp1",1804300000],["fp2",1804314400],["fp3",1804386800],
//         ["q",1804400400],["race",1804478400]]}]}
// "t" is the Unix time the file was made; "f1" holds at most two race
// weekends, the nearest first; "s" lists the sessions of a weekend in the
// order they start (Unix seconds, UTC). The panel turns those times into
// its own time zone and counts down to the next session with its own
// clock, so it needs no request per minute.
//
// The screen only says when a session is planned to start. It never says
// that a session is running or finished: the file has no live results.
//
// A build with -D USP_MINI_SPORTS=0 has no sports screen and asks for
// nothing.
#include <ArduinoJson.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "MiniCurrency.h"   // RatesAge
#include "MiniFlashText.h"  // USP_FLASH, USP_SNPRINTF(): texts stay in flash

#ifndef USP_MINI_SPORTS
#define USP_MINI_SPORTS 1
#endif
// A build that sets its own address or wait (below) is not a published
// build: it says so in /api/status ("miniSportsCustom"), and the release
// script refuses its image (tools/build_release_set.py).
#if defined(USP_SPORTS_URL) || defined(USP_SPORTS_BASE) || defined(USP_SPORTS_POLL_MIN)
#define USP_SPORTS_CUSTOM 1
#else
#define USP_SPORTS_CUSTOM 0
#endif
// Where the file is. A fork that collects its own file names its address
// here or with -D USP_SPORTS_URL=... in the build flags.
#ifndef USP_SPORTS_URL
#define USP_SPORTS_URL "https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/sports-data/sports.json"
#endif
// The folder of the other files, the tables and matches
// (MiniSportsTables.h); in a fork, -D USP_SPORTS_BASE=...
#ifndef USP_SPORTS_BASE
#define USP_SPORTS_BASE "https://raw.githubusercontent.com/iSentinel/ukraine-status-panel-mini/sports-data/"
#endif
// How often the file is asked, in minutes. The calendar changes seldom:
// every six hours. A device check may set a shorter time with
// -D USP_SPORTS_POLL_MIN=... to see several regular downloads.
#ifndef USP_SPORTS_POLL_MIN
#define USP_SPORTS_POLL_MIN 360
#endif

namespace uspmini {
// The address stays in flash: it is read only by the request (MiniClient).
constexpr char kSportsUrl[] USP_FLASH = USP_SPORTS_URL;
constexpr uint32_t kSportsPollMs = uint32_t(USP_SPORTS_POLL_MIN) * 60UL * 1000;
static_assert(USP_SPORTS_POLL_MIN >= 5 && USP_SPORTS_POLL_MIN <= 1440,
              "ask the calendar every 5 minutes to every day");
// GitHub keeps a copy of the file for some minutes; that copy is good too.
constexpr uint32_t kSportsMaxAgeSec = 600;
// The calendar is shown as old after two days (a cancelled or moved race
// may then be on the screen). It stays on the screen however old it gets
// (owner's choice of 2026-12-23).
constexpr uint32_t kSportsFreshSec = 2UL * 86400;
// A weekend stays on the screen for three hours after its last session
// (the race) starts; then the next weekend of the file is shown.
constexpr uint32_t kSportsAfterRaceSec = 3UL * 3600;
// A session more than 400 days away from the file's own time is a mistake.
constexpr int64_t kSportsSpanSec = 400LL * 86400;

constexpr int kSportsWeekends = 2;    // weekends kept from the file
constexpr int kSportsSessions = 5;    // sessions of one weekend (screen rows)
constexpr int kSportsNameBytes = 25;  // up to 24 letters and the end mark
constexpr int kSportsMaxRound = 40;   // a season has fewer rounds than this

// The kinds of sessions, in the order of a weekend. The place in this
// list is the number kept in SportsWeekend::kind.
enum class SportsSession : uint8_t {
  Practice1, Practice2, Practice3, SprintQualifying, Sprint, Qualifying, Race
};
constexpr int kSportsKinds = 7;
// The name of each kind in the file, in the order of SportsSession.
constexpr const char* kSportsSessionKeys[kSportsKinds] = {
    "fp1", "fp2", "fp3", "sq", "spr", "q", "race"};

/** One race weekend: its name and its sessions, earliest first. */
struct SportsWeekend {
  char name[kSportsNameBytes] = "";    // "Australian GP", plain Latin letters
  uint8_t round = 0;                   // round of the season, 1..40
  uint8_t count = 0;                   // sessions in use, 1..5
  uint8_t kind[kSportsSessions] = {};  // SportsSession of each session
  uint32_t start[kSportsSessions] = {};  // planned start, Unix seconds
};

/** What the panel keeps from the file. */
struct SportsSchedule {
  uint32_t at = 0;      // when the file was made
  uint8_t count = 0;    // weekends in use, 0..2 (0: none planned yet)
  SportsWeekend weekend[kSportsWeekends];
};

/** Find a session kind by its name in the file; false for an unknown one. */
inline bool sportsSessionKind(const char* key, uint8_t& out) {
  if (!key) return false;
  for (int kind = 0; kind < kSportsKinds; kind++) {
    if (strcmp(key, kSportsSessionKeys[kind]) == 0) {
      out = uint8_t(kind);
      return true;
    }
  }
  return false;
}

/**
 * True for a name the screen can show: 1 to 24 plain Latin letters,
 * digits, spaces and signs (the collector writes "Sao Paulo GP", not
 * "São Paulo GP").
 */
inline bool validSportsName(const char* name) {
  if (!name || !name[0]) return false;
  size_t length = 0;
  for (const char* c = name; *c; ++c, ++length) {
    if (*c < 0x20 || *c > 0x7E) return false;   // only printable ASCII
  }
  return length < size_t(kSportsNameBytes);
}

/**
 * Read one session, a pair such as ["q",1804400400]. The start must be
 * a whole number of seconds not more than 400 days from `fileAt`.
 *
 * @return true and the session in `kind` and `start`.
 */
inline bool parseSportsSession(JsonVariantConst item, uint32_t fileAt,
                               uint8_t& kind, uint32_t& start) {
  const JsonArrayConst pair = item.as<JsonArrayConst>();
  const JsonVariantConst when = pair[1];   // looked up once: smaller code
  if (pair.size() != 2 || !when.is<uint32_t>()) return false;
  if (!sportsSessionKind(pair[0].as<const char*>(), kind)) return false;
  start = when.as<uint32_t>();
  // The distance in either direction, in 32 bits (smaller code than
  // 64-bit numbers on the panel's chip).
  const uint32_t distance = start > fileAt ? start - fileAt : fileAt - start;
  return start && distance < uint32_t(kSportsSpanSec);
}

/**
 * Read one weekend. It is refused as a whole when anything is wrong: a
 * name the screen cannot show, a round outside 1..40, no session or more
 * than five, an unknown session, sessions not in the order they start,
 * the same kind twice, or a last session that is not the race.
 *
 * Fill a fresh slot in the unpublished schedule. The caller discards
 * the entire schedule on failure, so no second weekend copy is needed.
 */
inline bool fillSportsWeekend(JsonObjectConst item, uint32_t fileAt,
                              SportsWeekend& next) {
  if (next.count) return false;  // never append to an existing or partial slot
  const char* name = item[USP_KEY("n")].as<const char*>();
  const JsonVariantConst round = item[USP_KEY("r")];   // looked up once: smaller code
  if (!validSportsName(name) || !round.is<uint8_t>()) return false;
  next.round = round.as<uint8_t>();
  if (next.round < 1 || next.round > kSportsMaxRound) return false;
  const JsonArrayConst sessions = item[USP_KEY("s")].as<JsonArrayConst>();
  if (sessions.size() < 1 || sessions.size() > size_t(kSportsSessions)) return false;
  uint8_t seen = 0;   // one bit per kind already read
  for (JsonVariantConst session : sessions) {
    uint8_t& kind = next.kind[next.count];
    uint32_t& start = next.start[next.count];
    if (!parseSportsSession(session, fileAt, kind, start)) return false;
    if (seen & (1u << kind)) return false;   // the same kind twice
    if (next.count && start <= next.start[next.count - 1]) return false;
    seen |= uint8_t(1u << kind);
    ++next.count;
  }
  if (next.kind[next.count - 1] != uint8_t(SportsSession::Race)) return false;
  strncpy(next.name, name, sizeof(next.name) - 1);
  return true;
}

/** Planned start of the last session (the race) of a weekend. */
inline uint32_t sportsRaceStart(const SportsWeekend& weekend) {
  return weekend.count ? weekend.start[weekend.count - 1] : 0;
}

/**
 * Read the file. It is taken whole or not at all: another format, a time
 * of making later than tomorrow, more than two weekends, any weekend that
 * fillSportsWeekend() refuses, or weekends not in the order of their
 * races leave `out` unchanged and return false. An empty list of
 * weekends is good: no race is planned yet (between seasons).
 */
inline bool parseSports(JsonVariantConst root, int64_t now, SportsSchedule& out) {
  // Each key is looked up once: smaller code on the panel.
  const JsonVariantConst version = root[USP_KEY("v")], made = root[USP_KEY("t")];
  if (!version.is<int>() || version.as<int>() != 1) return false;
  if (!made.is<uint32_t>()) return false;
  SportsSchedule next;
  next.at = made.as<uint32_t>();
  if (!next.at || int64_t(next.at) > now + 86400) return false;
  const JsonArrayConst weekends = root[USP_KEY("f1")].as<JsonArrayConst>();
  if (weekends.isNull() || weekends.size() > size_t(kSportsWeekends)) return false;
  for (JsonVariantConst item : weekends) {
    SportsWeekend& weekend = next.weekend[next.count];
    if (!fillSportsWeekend(item.as<JsonObjectConst>(), next.at, weekend)) return false;
    const bool ordered = !next.count ||
        weekend.start[0] > sportsRaceStart(next.weekend[next.count - 1]);
    if (!ordered) return false;
    ++next.count;
  }
  out = next;
  return true;
}

/** How old the calendar is by the panel's clock (`now`, Unix seconds). */
inline RatesAge sportsAge(int64_t now, uint32_t at) {
  const int64_t age = now - int64_t(at);
  return age < int64_t(kSportsFreshSec) ? RatesAge::Fresh : RatesAge::Stale;
}

/**
 * The weekend to show at `now`: the first one whose race started less
 * than three hours ago or has not started yet. nullptr when every weekend
 * of the file is over (or the file has none).
 */
inline const SportsWeekend* sportsShownWeekend(const SportsSchedule& schedule,
                                               int64_t now) {
  for (int i = 0; i < schedule.count; i++) {
    const SportsWeekend& weekend = schedule.weekend[i];
    if (int64_t(sportsRaceStart(weekend)) + kSportsAfterRaceSec > now) return &weekend;
  }
  return nullptr;
}

/** Index of the first session that has not started at `now`; -1: none. */
inline int sportsNextSession(const SportsWeekend& weekend, int64_t now) {
  for (int i = 0; i < weekend.count; i++) {
    if (int64_t(weekend.start[i]) > now) return i;
  }
  return -1;
}

/**
 * Write the time left until a start, `seconds` ahead, in two units at
 * most: "2 d 5 h", "5 h 12 min" or "12 min". Minutes are counted up, so
 * the line says "1 min" until the very start. `units` are the words for
 * day, hour and minute in the language of the screen.
 */
inline void formatSportsCountdown(int64_t seconds, const char* const (&units)[3],
                                  char* out, size_t size) {
  // A start is never more than 400 days away (parseSportsSession()), so
  // the time fits 32 bits; the limit only keeps a wrong value harmless.
  const uint32_t capped = seconds <= 0 ? 0 :
      seconds > 2000000000 ? 2000000000u : uint32_t(seconds);
  const uint32_t minutes = (capped + 59) / 60;
  const long days = long(minutes / 1440), hours = long(minutes / 60 % 24);
  const long rest = long(minutes % 60);
  if (days) USP_SNPRINTF(out, size, "%ld %s %ld %s", days, units[0], hours, units[1]);
  else if (hours) USP_SNPRINTF(out, size, "%ld %s %ld %s", hours, units[1], rest, units[2]);
  else USP_SNPRINTF(out, size, "%ld %s", rest, units[2]);
}
}  // namespace uspmini
