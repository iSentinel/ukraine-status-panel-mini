#pragma once
// The fuel prices the panel has, and the requests for them (MiniFuel.h: the
// files and how they are read). One set of rows is filled from two files:
// the chains (fuel.json) and the average of Ukraine (fuel-average.json). A
// file is asked only while one of its rows is chosen.
#include "MiniClient.h"   // DataFile
#include "MiniFuel.h"

#if USP_MINI_FUEL
namespace uspmini {
class FuelFeed {
 public:
  /** Download the files of the chosen rows `list` (bits of the "miniFuel"
   *  setting); 0 switches them off. */
  void choose(MiniClient& client, uint8_t list);
  /** The file that should be asked now, or -1: its rows are chosen and the
   *  wait after its last request is over. */
  int due(uint32_t now) const;
  /** Download one file once. Good prices replace the old ones of its rows;
   *  after a failure the old ones stay, and the screen marks them as old by
   *  their age. */
  void ask(MiniClient& client, int file);

  /** The last prices read, or nullptr when there are none. How old they are
   *  is told by their own time: see fuelAge(). `at` is the time of the
   *  newest file read. */
  const FuelPrices* prices() const { return prices_.at ? &prices_ : nullptr; }
  /** Grows each time new prices come or go, so the screen redraws. */
  uint32_t revision() const { return revision_; }
  /** Why the last request failed ("" after a good one): of the first chosen
   *  file that failed, else of the first chosen file. */
  const char* error() const { return files_[shown()].error; }
  /** HTTP code of the last request of that same file (0: none yet). */
  int status() const { return files_[shown()].status; }
#if USP_MINI_FUEL_AVERAGE
  /** Independent evidence of the average row, including cached data age. */
  FuelAverageReceipt averageReceipt() const {
    static_assert(kFuelFiles[1].mask == kFuelAverageMask, "average file index");
    const DataFile& file = files_[1];
    return {bool(list_ & kFuelAverageMask), file.tried, file.tried && textEmpty(file.error),
            file.status, made_[1], prices_.chainAt[kFuelAverage]};
  }
#endif

 private:
  void newest();
  int shownFile() const;
  // The same; a build with one file needs no search.
  int shown() const { return kFuelFileCount > 1 ? shownFile() : 0; }

  FuelPrices prices_;
  DataFile files_[kFuelFileCount];        // in the order of kFuelFiles
  uint32_t made_[kFuelFileCount] = {};    // time of the last good file; 0: none
  uint32_t revision_ = 0;
  uint8_t list_ = 0;                      // the chosen rows; 0: switched off
};

extern FuelFeed fuelFeed;
}  // namespace uspmini
#endif  // USP_MINI_FUEL
