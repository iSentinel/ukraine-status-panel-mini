#pragma once
// GET /api/info: what this panel is and what its firmware can do, for
// programs such as the hub (docs/LOCAL_API.md). Everything here stays the
// same until the next restart; the state of the panel is in /api/status.
//
// The build flags USP_MINI_... must be known where this file is included:
// one that is missing stops the build, so a feature cannot silently
// disappear from the list.
#include "MiniEventLog.h"   // USP_MINI_HISTORY
#include "StatusJson.h"     // member()
#include "MiniRotation.h"   // namedPage(), pageName()

// The names of the features of this build as a JSON list: first the ones
// that every build has. A feature that needs another one is written inside it.
// The names are those of tools/feature_list.py: tests/test_portal_info.py.
#define USP_IF_1(text) text
#define USP_IF_0(text) ""
#define USP_IF_PICK(flag, text) USP_IF_##flag(text)
#define USP_IF(flag, text) USP_IF_PICK(flag, text)
#define USP_FEATURE_NAMES                                         \
  "\"weather\",\"weather2\",\"air\""                               \
  USP_IF(USP_MINI_POWER, ",\"power\""                             \
    USP_IF(USP_MINI_SHELLY, ",\"voltage\"")                       \
    USP_IF(USP_MINI_POWER_TOTALS, ",\"powerTotals\"")             \
    USP_IF(USP_MINI_HOME_DIAG, ",\"homeDiag\""))                  \
  USP_IF(USP_MINI_MQTT, ",\"mqtt\"")                              \
  USP_IF(USP_MINI_WIDGETS, ",\"widgets\""                         \
    USP_IF(USP_MINI_MQTT, USP_IF(USP_MINI_MQTT_WIDGETS, ",\"mqttWidgets\""))) \
  USP_IF(USP_MINI_CURRENCY, ",\"currency\"")                      \
  USP_IF(USP_MINI_CRYPTO, ",\"crypto\"")                          \
  USP_IF(USP_MINI_FUEL, ",\"fuel\""                               \
    USP_IF(USP_MINI_FUEL_AVERAGE, ",\"fuelAverage\""))            \
  USP_IF(USP_MINI_SPORTS, ",\"sports\""                           \
    USP_IF(USP_MINI_EVENTS, ",\"events\""                         \
      USP_IF(USP_MINI_MEDS, ",\"meds\"")))                        \
  USP_IF(USP_MINI_AIDA64, ",\"aida64\"")                          \
  USP_IF(USP_MINI_ALERT_MAP, ",\"map\"")                          \
  USP_IF(USP_MINI_ALERT_RELAY, ",\"alertRelay\"")                 \
  USP_IF(USP_MINI_NEW_YEAR, ",\"newYear\"")                       \
  USP_IF(USP_MINI_NEAREST, ",\"nearest\"")                        \
  USP_IF(USP_MINI_WORLD_CLOCK, ",\"world\"")                      \
  USP_IF(USP_MINI_CLOCK_WEATHER, ",\"clockWeather\"")             \
  USP_IF(USP_MINI_DIAG_SCREEN, ",\"diag\"")                       \
  USP_IF(USP_MINI_SMART_ROTATION, ",\"smartRotation\"")           \
  USP_IF(USP_MINI_OWN_SCREENS, ",\"ownScreens\"")                 \
  USP_IF(USP_MINI_THEMES, ",\"themes\"")                          \
  USP_IF(USP_MINI_TIMER, ",\"timer\"")                            \
  USP_IF(USP_MINI_SAVING, ",\"saving\"")                          \
  USP_IF(USP_MINI_HISTORY, ",\"history\"")

namespace smalltv {
// The texts are borrowed: they must live until writePortalInfo() returns.
struct PortalInfo {
  const char* id;        // "usp-ultra-4d5e6f", also when the owner renamed the panel
  const char* board;     // "sdc2", as in the names of the builds
  const char* variant;   // the set of features, as in /api/status
  const char* version;
  const char* build;     // source commit (BuildId.h)
  uint16_t width, height;                 // the display, in dots
  uint16_t message, values, events;        // largest request bodies, in bytes
};

// The screens of this build, with the names that /api/screen takes.
template <class Out> void writeInfoScreens(Out& out) {
  uspmini::Page page;
  for (uint8_t i = 0; uspmini::namedPage(i, page); ++i) {
    if (i) out.write(uint8_t(','));
    jsonout::text(out, uspmini::pageName(page));
  }
}

// The whole answer. "api" grows only when a program written for the number
// before would no longer work; new fields and names do not change it.
template <class Out> void writePortalInfo(Out& out, const PortalInfo& info) {
  using statusout::member;
  member(out, PSTR("{\"api\":1,\"id\":"), info.id);
  member(out, PSTR(",\"board\":"), info.board);
  member(out, PSTR(",\"variant\":"), info.variant);
  member(out, PSTR(",\"version\":"), info.version);
  member(out, PSTR(",\"build\":"), info.build);
  member(out, PSTR(",\"display\":{\"w\":"), info.width);
  member(out, PSTR(",\"h\":"), info.height);
  jsonout::raw(out, PSTR(",\"shape\":\"square\"},\"features\":["));
  jsonout::raw(out, PSTR(USP_FEATURE_NAMES));
  jsonout::raw(out, PSTR("],\"screens\":["));
  writeInfoScreens(out);
  member(out, PSTR("],\"limits\":{\"message\":"), info.message);
  member(out, PSTR(",\"values\":"), info.values);
  member(out, PSTR(",\"events\":"), info.events);
  jsonout::raw(out, PSTR("}}"));
}
}  // namespace smalltv
