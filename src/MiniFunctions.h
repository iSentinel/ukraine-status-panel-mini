#pragma once
// One way to plug an optional function into the firmware (issue 568).
//
// A function (fuel prices, for example) is one row of the table
// kPanelFunctions: what the firmware has to call, and when. The download
// loop (MiniClient.cpp), the screens (MiniMode.cpp) and GET /api/status
// (WebPortal.cpp) go through the table and do not know the function by
// name. The saved choices that are whole numbers have a table of their own,
// kFunctionNumbers in Settings.cpp.
//
// The alert check is not in the table. It always goes first, and a function
// gets a turn only in the free time between two checks (MiniClient::
// serviceLowPriority()), so no row can delay it.
//
// To add a function: docs/LOCAL_API.md, "Rules for a new function".
#include <stdint.h>
#include "MiniCities.h"     // Language
#include "MiniFlashText.h"  // flashPart()
#include "MiniFuel.h"       // USP_MINI_FUEL
#include "MiniRotation.h"   // Page
#include "StatusJson.h"     // StatusOut

struct ClockSettings;

// The texts of the status are written by one copy of the code, the one in
// WebPortal.cpp. Without these lines every function file has its own.
namespace smalltv::jsonout {
extern template void text(StatusOut& out, const char* value);
extern template void reason(StatusOut& out, const char* value);
}  // namespace smalltv::jsonout

namespace uspmini {
class MiniClient;

/** One function. Every part is needed: a function without a source of its
 *  own gives a due() that is always false. */
struct PanelFunction {
  Page page;   // its screen
  /** New settings. `shown`: the screen is in the rotation; a function that
   *  is not shown asks its source for nothing. */
  void (*configure)(MiniClient& client, const ClockSettings& clock, bool shown);
  /** True when its source should be asked now. Called all the time. */
  bool (*due)(uint32_t now);
  /** Ask the source once. Called only when due() is true and there is free
   *  time before the next alert check; one call makes one request. */
  void (*fetch)(MiniClient& client, uint32_t now);
  /** A number that changes whenever the values have to be drawn again. */
  uint32_t (*drawKey)(const ClockSettings& clock);
  /** The title, once for each full repaint. */
  void (*drawTitle)(Language lang, uint16_t bg);
  /** All the rest, after a full repaint and when drawKey() has changed. */
  void (*drawValues)(Language lang, const ClockSettings& clock, uint16_t bg);
  /** Its part of GET /api/status, each member with a comma in front. */
  void (*writeStatus)(smalltv::StatusOut& out);
};

// The functions of this build (MiniFunctions.cpp).
constexpr int kPanelFunctionCount = USP_MINI_FUEL ? 1 : 0;
extern const PanelFunction kPanelFunctions[];   // in flash

/** The row of the function that draws `page`, or nullptr. The row is in
 *  flash: read it with flashPart(). */
const PanelFunction* functionOf(Page page);
}  // namespace uspmini
