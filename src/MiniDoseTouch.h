#pragma once
// The reminder of medicines on the square glass (build flag
// USP_SQUARE_SCREEN): which dose the finger has answered. The owner's guide
// is in docs/MEDICINES.md.
//
// An answer waits for kUndoMs after the last touch, and until then a second
// touch takes it back. Only then it is saved. A saved dose keeps its place
// until the whole page is answered: no other medicine moves under the finger.
//
// Pure rules and the places of the parts: MiniSquareDoses.h draws them
// there, and tests/test_dose_touch.cpp tries the rules on a computer.
#include <stdint.h>
#include "MiniGlassMenu.h"   // Area
#include "MiniMeds.h"

namespace uspmini {
// ---- places on the glass, in points ----
/** A dose among `count` ones; four of them are lower than three. */
constexpr Area doseArea(int i, int count) {
  return count < kDoseRows ? Area{16, 66 + 92 * i, 448, 84} : Area{16, 62 + 71 * i, 448, 65};
}
constexpr Area kLaterArea{16, 350, 220, 56}, kSkipArea{244, 350, 220, 56};

class DoseTouch {
 public:
  static constexpr uint32_t kUndoMs = 5000;   // so long an answer can be taken back
  enum class Step : uint8_t { Open, Chosen, Saved };
  struct Row {
    uint32_t plan = 0;   // which dose it is, see Dose
    uint8_t med = 0;
    Step step = Step::Open;
    DoseState answer = DoseState::Due;   // for Chosen and Saved
  };

  /** Put the first doses of doseRows() on the page; `count` may be larger. */
  void show(const DoseRow (&doses)[kDoseRows], int count) {
    count_ = uint8_t(count < kDoseRows ? count : kDoseRows);
    for (int i = 0; i < count_; ++i) {
      rows_[i] = Row();
      rows_[i].plan = doses[i].dose.plan;
      rows_[i].med = doses[i].dose.med;
    }
    failed_ = false;
  }
  /** A new reminder comes: only the answers still to be saved stay. */
  void forgetOpen() {
    uint8_t kept = 0;
    for (int i = 0; i < count_; ++i)
      if (rows_[i].step == Step::Chosen) rows_[kept++] = rows_[i];
    count_ = kept;
  }
  void clear() { count_ = 0; }

  /** A tap on the glass. @return true when it changed something */
  bool tap(int x, int y, uint32_t now) {
    bool changed = false;
    for (int i = 0; i < count_; ++i) {
      Row& row = rows_[i];
      if (!doseArea(i, count_).has(x, y) || row.step == Step::Saved) continue;
      choose(row, row.step == Step::Open ? DoseState::Taken : DoseState::Due);
      changed = true;
    }
    if (kLaterArea.has(x, y)) changed = chooseOpen(DoseState::Later);
    if (kSkipArea.has(x, y)) changed = chooseOpen(DoseState::Skipped);
    if (changed) { touchedAt_ = now; failed_ = false; }
    return changed;
  }
  /** The next answer to save now, or nullptr. */
  const Row* toSave(uint32_t now) const {
    if (uint32_t(now - touchedAt_) < kUndoMs) return nullptr;
    for (int i = 0; i < count_; ++i) if (rows_[i].step == Step::Chosen) return &rows_[i];
    return nullptr;
  }
  /** It could not be saved: try again as long after `now` as after a touch. */
  void saveFailed(uint32_t now) { touchedAt_ = now; failed_ = true; }
  bool failed() const { return failed_; }
  /** Dose `i` has this state now, for example after its four hours. */
  void known(int i, DoseState state) {
    if (rows_[i].step == Step::Chosen || state == DoseState::Due) return;
    rows_[i].step = Step::Saved;
    rows_[i].answer = state;
  }
  /** This dose has its answer now, from the glass or from the settings page.
   *  A touch that is not saved yet is older and no longer counts. */
  void answered(uint32_t plan, uint8_t med, DoseState state) {
    for (int i = 0; i < count_; ++i) {
      if (rows_[i].plan != plan || rows_[i].med != med) continue;
      rows_[i].step = Step::Saved;
      rows_[i].answer = state;
      failed_ = false;
    }
  }
  /** Nothing is left to answer here: the next doses may come. */
  bool done() const {
    for (int i = 0; i < count_; ++i) if (rows_[i].step != Step::Saved) return false;
    return true;
  }
  int count() const { return count_; }
  const Row& row(int i) const { return rows_[i]; }

 private:
  static void choose(Row& row, DoseState answer) {
    row.step = answer == DoseState::Due ? Step::Open : Step::Chosen;
    row.answer = answer;
  }
  bool chooseOpen(DoseState answer) {
    bool any = false;
    for (int i = 0; i < count_; ++i)
      if (rows_[i].step == Step::Open) { choose(rows_[i], answer); any = true; }
    return any;
  }
  Row rows_[kDoseRows];
  uint32_t touchedAt_ = 0;
  uint8_t count_ = 0;
  bool failed_ = false;
};
}  // namespace uspmini
