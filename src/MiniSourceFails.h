#pragma once
// How often each data source failed since the panel started (audit A10).
//
// /api/status shows the last error of a source only until its next good
// answer, so a source that fails now and then looks healthy when you happen
// to look. These counts stay until a restart. The alert source is not here:
// it has its own counts (miniAlertChecks and miniAlertGoodChecks).
// Only plain C++ here, so the host test can check it
// (tests/test_source_fails.cpp).
#include <stdint.h>
#include "MiniFlashText.h"   // USP_FLASH

namespace uspmini {

// To add a source: a name here and in kSourceNames, and a call of note() where
// its request ends.
enum class Source : uint8_t {
  Weather, Weather2, Air, Power, Targets, Map, Currency, Crypto, Fuel, Sports, Update, Shelly,
  SvitloBot, Backup
};
constexpr uint8_t kSourceCount = uint8_t(Source::Backup) + 1;
// Their names in /api/status and on the web page, kept in flash.
constexpr char kSourceNames[kSourceCount][10] USP_FLASH = {
    "weather", "weather2", "air", "power", "targets", "map", "currency",
    "crypto", "fuel", "sports", "update", "shelly", "svitlobot",
    "backup"};   // the backup source of the outage schedule

class SourceFails {
 public:
  /** Called when a request to `source` ended; `ok`: it brought a valid answer. */
  void note(Source source, bool ok) {
    uint16_t& count = counts_[uint8_t(source)];
    if (!ok && count < UINT16_MAX) ++count;   // stops there, never starts again from 0
  }
  uint16_t of(Source source) const { return counts_[uint8_t(source)]; }

 private:
  uint16_t counts_[kSourceCount] = {};
};

}  // namespace uspmini
