#pragma once
// The parts of the reply of GET /api/view: the numbers behind the pictures of
// the settings page (the alert map, the outage schedule, the forecast).
// docs/LOCAL_API.md describes the reply.
//
// Everything is copied from what the panel already has in memory: nothing
// here starts a download or keeps anything. It needs no part of the web
// server, so tests/test_view_json.cpp tries it on a computer.
#include "MiniAlertMap.h"
#include "MiniData.h"
#include "MiniPowerPlan.h"
#include "MiniRotation.h"   // shownDegrees()
#include "StatusJson.h"

namespace smalltv {
/**
 * The levels of the alert map: `,"map":"0010..."`, one digit for each area in
 * the order of the shapes table. The digit is the level of the whole area
 * plus 3 times the higher level of its districts (0 to 8).
 *
 * @param fresh  false when the levels are too old to be shown as current
 * @param ageSec seconds since the levels were received
 */
template <class Out>
void writeViewMap(Out& out, const uspmini::AlertMap& map, bool fresh, uint32_t ageSec) {
  char digits[uspmini::kMapAreas + 1] = {};
  for (uint8_t area = 1; area <= uspmini::kMapAreas; ++area)
    digits[area - 1] = char('0' + map.whole(area) + 3 * map.districts(area));
  const char* const text = digits;
  statusout::member(out, PSTR(",\"map\":"), text);
  statusout::member(out, PSTR(",\"mapFresh\":"), fresh);
  statusout::member(out, PSTR(",\"mapAgeSec\":"), ageSec);
}

/**
 * The schedule of one day after `key`: a list of `[start,end,kind]` in
 * minutes of the day. Kinds are the numbers of PowerSlot: 1 no outage
 * planned, 2 outage, 3 possible outage. A gap means that nothing is known.
 */
template <class Out>
void writeViewDay(Out& out, const char* key, const uspmini::PowerDay& day) {
  jsonout::raw(out, key);
  out.write('[');
  for (uint8_t i = 0; i < day.count; ++i) {
    const uspmini::PowerInterval& slot = day.slots[i];
    if (i) out.write(',');
    statusout::member(out, PSTR("["), unsigned(slot.start));
    statusout::member(out, PSTR(","), unsigned(slot.end));
    statusout::member(out, PSTR(","), unsigned(slot.kind));
    out.write(']');
  }
  out.write(']');
}

/** Whole degrees after `key`, rounded as on the panel's screen. */
template <class Out> void writeDegrees(Out& out, const char* key, float degrees) {
  statusout::member(out, key, int(uspmini::shownDegrees(degrees)));
}

/**
 * The weather now and the forecast days.
 *
 * @param place name of the place these numbers are about
 */
template <class Out>
void writeViewWeather(Out& out, const uspmini::Weather& w, const char* place, bool fresh) {
  using statusout::member;
  member(out, PSTR(",\"weather\":{\"place\":"), place);
  member(out, PSTR(",\"fresh\":"), fresh);
  writeDegrees(out, PSTR(",\"temp\":"), w.temp);
  writeDegrees(out, PSTR(",\"feels\":"), w.feels);
  member(out, PSTR(",\"humidity\":"), unsigned(lroundf(w.humidity)));
  // The weather service may give no wind.
  if (w.wind >= 0) member(out, PSTR(",\"wind\":"), unsigned(lroundf(w.wind)));
  member(out, PSTR(",\"code\":"), unsigned(w.code));
  jsonout::raw(out, PSTR(",\"days\":["));
  for (uint8_t i = 0; i < w.forecastDays; ++i) {
    const char* const date = w.days[i].date;
    if (i) out.write(',');
    member(out, PSTR("["), date);
    writeDegrees(out, PSTR(","), w.days[i].high);
    writeDegrees(out, PSTR(","), w.days[i].low);
    out.write(']');
  }
  jsonout::raw(out, PSTR("]}"));
}
}  // namespace smalltv
