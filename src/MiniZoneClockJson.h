// MiniZoneClockJson.h — the clocks of other cities in the settings JSON.
//
// One clock is an object {"tz": IANA name, "tzPosix": rule, "label": name}.
// The second clock of the clock screen is one such object ("clock2"); the
// world clock screen keeps a list of up to four ("worldClocks").
//
// Every check happens before anything is copied, so a wrong value changes
// nothing: the screen never shows half of an old and half of a new city.
// Plain C++ without the chip, tested on a computer
// (tests/test_world_clock.cpp).
#pragma once
#include <ArduinoJson.h>
#include "MiniFlashText.h"   // USP_KEY(): JSON keys kept in flash
#include "MiniJsonText.h"
#include "MiniWorldClock.h"
#include "MiniZoneOffset.h"

namespace uspmini {

/** True for a time zone rule the panel can show correctly (see quarterHourRule()). */
inline bool quarterHourRuleText(const char* text, size_t size) {
  return printableAscii(text, size) && quarterHourRule(text);
}

/**
 * True when `o` is a valid clock for the fields `tz`, `posix` and `label`:
 * all three present (empty strings are fine), each fits its field, the
 * names are printable, and the rule is one the panel shows correctly.
 */
template <size_t A, size_t B, size_t C>
bool validZone(const char (&tz)[A], const char (&posix)[B], const char (&label)[C],
               JsonObjectConst o) {
  return !o.isNull() && fitsChecked(tz, o[USP_KEY("tz")], printableAscii) &&
         fitsChecked(posix, o[USP_KEY("tzPosix")], quarterHourRuleText) &&
         fitsChecked(label, o[USP_KEY("label")], validUtf8Text);
}

/** Copy a clock that validZone() has accepted. */
template <size_t A, size_t B, size_t C>
void copyZone(char (&tz)[A], char (&posix)[B], char (&label)[C], JsonObjectConst o) {
  copyText(tz, o[USP_KEY("tz")]);
  copyText(posix, o[USP_KEY("tzPosix")]);
  copyText(label, o[USP_KEY("label")]);
}

/** True when `v` is a list of at most four valid clocks (see validZone()). */
inline bool validWorldClockList(JsonVariantConst v) {
  const JsonArrayConst list = v.as<JsonArrayConst>();
  if (list.isNull() || list.size() > size_t(kWorldClocks)) return false;
  const ZoneClock sizes{};   // only its field sizes are used
  for (JsonVariantConst one : list)
    if (!validZone(sizes.tz, sizes.posix, sizes.label, one.as<JsonObjectConst>())) return false;
  return true;
}

/**
 * Take the list `v` into `clocks`: the clocks in the list in their order,
 * the rest switched off. A list that validWorldClockList() refuses changes
 * nothing and gives false.
 */
inline bool readWorldClockList(JsonVariantConst v, ZoneClock (&clocks)[kWorldClocks]) {
  if (!validWorldClockList(v)) return false;
  int n = 0;
  for (JsonVariantConst one : v.as<JsonArrayConst>()) {
    ZoneClock& w = clocks[n++];
    copyZone(w.tz, w.posix, w.label, one.as<JsonObjectConst>());
  }
  for (; n < kWorldClocks; n++) clocks[n].tz[0] = clocks[n].posix[0] = clocks[n].label[0] = 0;
  return true;
}

}  // namespace uspmini
