#pragma once
// The fuel prices as a function of the panel: the parts that the table in
// MiniFunctions.cpp names. What each part has to do: MiniFunctions.h.
#include "MiniFunctions.h"

#if USP_MINI_FUEL
namespace uspmini {
namespace fuel {
void configure(MiniClient& client, const ClockSettings& clock, bool shown);
bool due(uint32_t now);
void fetch(MiniClient& client, uint32_t now);
uint32_t drawKey(const ClockSettings& clock);
void drawTitle(Language lang, uint16_t bg);
void drawValues(Language lang, const ClockSettings& clock, uint16_t bg);
void writeStatus(smalltv::StatusOut& out);
}  // namespace fuel
}  // namespace uspmini
#endif
