// The ticks in the reminder of medicines on the square glass: a touch, a
// second touch that takes it back, the two buttons, and when to save.
#include "../src/MiniDoseTouch.h"
#include <cassert>
#include <cstdio>

using namespace uspmini;
using Step = DoseTouch::Step;

namespace {
constexpr uint32_t kStart = 0xFFFFF000u;   // the time starts again soon

/** A page with `count` doses. */
DoseTouch pageOf(int count) {
  DoseRow doses[kDoseRows];
  for (int i = 0; i < kDoseRows; ++i) {
    doses[i].dose.plan = 1000;
    doses[i].dose.med = uint8_t(i);
  }
  DoseTouch page;
  page.show(doses, count);
  return page;
}
bool tap(DoseTouch& page, const Area& a, uint32_t now = kStart) {
  return page.tap(a.x + a.w / 2, a.y + a.h / 2, now);
}

/** No two parts of the page share a point, and all are above the last line. */
void testPlaces() {
  for (int count = 1; count <= kDoseRows; ++count) {
    for (int i = 1; i < count; ++i)
      assert(doseArea(i - 1, count).y + doseArea(i - 1, count).h < doseArea(i, count).y);
    assert(doseArea(count - 1, count).y + doseArea(count - 1, count).h < kLaterArea.y);
  }
  assert(kLaterArea.x + kLaterArea.w < kSkipArea.x && kSkipArea.y + kSkipArea.h < kCurtainHeight);
}

void testTick() {
  DoseTouch page = pageOf(2);
  assert(!page.toSave(kStart) && !page.done() && !page.tap(240, 470, kStart));
  assert(tap(page, doseArea(1, 2)));
  assert(page.row(1).step == Step::Chosen && page.row(1).answer == DoseState::Taken);
  assert(!page.toSave(kStart + DoseTouch::kUndoMs - 1));
  assert(page.toSave(kStart + DoseTouch::kUndoMs) == &page.row(1));
  assert(tap(page, doseArea(1, 2)));
  assert(page.row(1).step == Step::Open && !page.toSave(kStart + 2 * DoseTouch::kUndoMs));
}

/** Every touch gives all the answers their time again. */
void testLastTouchCounts() {
  DoseTouch page = pageOf(2);
  tap(page, doseArea(0, 2));
  tap(page, doseArea(1, 2), kStart + 3000);
  assert(!page.toSave(kStart + DoseTouch::kUndoMs));
  assert(page.toSave(kStart + 3000 + DoseTouch::kUndoMs) == &page.row(0));
}

void testButtons() {
  DoseTouch page = pageOf(3);
  tap(page, doseArea(0, 3));
  assert(tap(page, kLaterArea) && !tap(page, kSkipArea));   // nothing is open any more
  assert(page.row(0).answer == DoseState::Taken && page.row(2).answer == DoseState::Later);
  tap(page, doseArea(2, 3));
  assert(tap(page, kSkipArea) && page.row(1).answer == DoseState::Later &&
         page.row(2).answer == DoseState::Skipped);
}

void testSaved() {
  DoseTouch page = pageOf(2);
  const uint32_t late = kStart + DoseTouch::kUndoMs;
  tap(page, doseArea(0, 2));
  page.saveFailed(late);
  assert(page.failed() && !page.toSave(late) && page.toSave(late + DoseTouch::kUndoMs));
  page.answered(1000, 0, DoseState::Taken);
  assert(!page.failed() && !tap(page, doseArea(0, 2)) && !page.done());
  page.known(1, DoseState::Due);
  assert(page.row(1).step == Step::Open);
  page.known(1, DoseState::Skipped);   // answered on the settings page
  assert(page.done() && page.row(1).answer == DoseState::Skipped);
}

/** The settings page answers a dose that was just touched: its answer is the
 *  newer one. The touch on the other dose is still saved. */
void testAnsweredElsewhere() {
  DoseTouch page = pageOf(2);
  const uint32_t late = kStart + DoseTouch::kUndoMs;
  tap(page, kSkipArea);
  page.answered(1000, 0, DoseState::Taken);
  assert(page.row(0).answer == DoseState::Taken && page.toSave(late) == &page.row(1));
  page.answered(1001, 1, DoseState::Taken);   // another time of the same medicine
  assert(page.toSave(late) == &page.row(1));
}

void testNewReminder() {
  DoseTouch page = pageOf(6);
  assert(page.count() == kDoseRows);
  tap(page, doseArea(2, 4));
  page.forgetOpen();
  assert(page.count() == 1 && page.row(0).med == 2 && page.toSave(kStart + DoseTouch::kUndoMs));
  page.clear();
  assert(page.done() && !page.toSave(kStart + DoseTouch::kUndoMs));
}
}  // namespace

int main() {
  testPlaces();
  testTick();
  testLastTouchCounts();
  testButtons();
  testSaved();
  testAnsweredElsewhere();
  testNewReminder();
  std::puts("dose touch tests passed");
}
