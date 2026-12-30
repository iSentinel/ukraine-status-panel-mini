#include "MiniOccupied.h"
#include "MiniAlertMap.h"   // USP_MINI_ALERT_MAP
#if USP_MINI_ALERT_MAP
namespace uspmini {
// Not in the header: every file that reads the table would get a copy of it.
uint8_t OccupiedReader::byte() { return USP_TEXT_BYTE(kOccupiedRuns,at_++); }
}  // namespace uspmini
#endif  // USP_MINI_ALERT_MAP
