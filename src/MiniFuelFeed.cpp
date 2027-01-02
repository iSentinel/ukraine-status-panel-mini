// The requests for the fuel prices (MiniFuelFeed.h).
#include "MiniFuelFeed.h"

#if USP_MINI_FUEL
namespace uspmini {
FuelFeed fuelFeed;

// The time of the prices is that of the newest file read (0: none), and
// the screen draws them again.
void FuelFeed::newest() {
  prices_.at = 0;
  for (uint32_t made : made_)
    if (made > prices_.at) prices_.at = made;
  ++revision_;
}

// A file whose rows were switched on or off starts again: its prices are
// forgotten, and when chosen its first request comes as soon as a low
// priority one may run.
void FuelFeed::choose(MiniClient& client, uint8_t list) {
  if (list == list_) return;
  for (int file = 0; file < kFuelFileCount; file++) {
    const uint8_t mask = kFuelFiles[file].mask;
    const bool chosen = list & mask;
    if (chosen == bool(list_ & mask)) continue;
    files_[file] = DataFile{};
    files_[file].error = chosen ? PSTR("not checked") : PSTR("disabled");
    made_[file] = 0;
    // With one file nothing is shown once it is forgotten (prices() needs
    // a time), and the next good file fills every row anew: no rows to
    // clear.
    if (kFuelFileCount > 1) forgetFuelRows(prices_, mask);
    newest();
  }
  list_ = list;
  client.forgetPause(Source::Fuel);
}

// The file whose error and HTTP code the status page shows: the first
// chosen file that failed, else the first chosen file.
int FuelFeed::shownFile() const {
  int shown = -1;
  for (int file = 0; file < kFuelFileCount; file++) {
    if (!(list_ & kFuelFiles[file].mask)) continue;
    if (!textEmpty(files_[file].error)) return file;
    if (shown < 0) shown = file;
  }
  return shown < 0 ? 0 : shown;
}

int FuelFeed::due(uint32_t now) const {
  for (int file = 0; file < kFuelFileCount; file++)
    if ((list_ & kFuelFiles[file].mask) && files_[file].due(now)) return file;
  return -1;
}

void FuelFeed::ask(MiniClient& client, int file) {
  if (kFuelFileCount == 1) file = 0;   // lets a build with one file drop the table look-ups
  DataFile& feed = files_[file];
  JsonDocument doc;
  if (client.askDataFile(kFuelFiles[file].url, kFuelMaxAgeSec, feed, doc)) {
    if (parseFuel(doc.as<JsonVariantConst>(), int64_t(time(nullptr)), prices_,
                  kFuelFiles[file].mask)) {
      made_[file] = prices_.at;   // parseFuel() set the time of this file
      newest();
    } else {
      feed.error = PSTR("invalid fuel data");
    }
  }
  // Both files come from one server, so they share one growing pause. It
  // ends when no chosen file is left without a good answer.
  client.finishDataFile(Source::Fuel, feed, kFuelPollMs, textEmpty(error()));
}
}  // namespace uspmini
#endif  // USP_MINI_FUEL
