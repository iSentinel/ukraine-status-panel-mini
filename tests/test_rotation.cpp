// Tries the screen rotation (src/MiniRotation.h) on a computer, mostly the
// "full-screen alert in rotation" mode (USP-091..098). Build and run from
// the repository folder:
//   g++ -std=c++17 -Wall -Wextra -I src tests/test_rotation.cpp -o /tmp/test_rotation
//   /tmp/test_rotation
//
// Checks: old settings behave as before, the alert screen joins the
// rotation only while an alert is on (also when its data is old), the other
// screens keep their turn when it comes or goes, switching the priority
// screen on and off during an alert, a 24-hour alert and millis() overflow.
#include <cstdio>
#include "MiniRotation.h"

using namespace uspmini;

namespace {

// Clock, weather and power, 15 seconds each (the example of the proposal).
constexpr uint16_t kScreens = kTimePageMask | kWeatherPageMask | kPowerPageMask;
constexpr uint16_t kSec = 15;
constexpr uint32_t kStep = kSec * 1000u;

// Prints one check and gives 1 when it failed.
int check(const char* name, bool ok) {
  std::printf("%-55s %s\n", name, ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}

// One rotation step with the settings of the panel: what read() in
// MiniMode.cpp does.
Page step(Rotation& r, uint32_t now, Alert alert, bool priority, bool inRotation) {
  const uint16_t mask = rotationScreens(kScreens, alert, priority, inRotation);
  return r.update(now, mask, kSec, interruptRotation(alert, priority));
}

// The bits and helpers of the alert screen.
int testBits() {
  int failed = 0;
  failed += check("SvitloBot is opt-in",!(kDefaultScreens&kSvitlobotPageMask));
  failed += check("SvitloBot after rates",screenAt(kCryptoPageMask|kSvitlobotPageMask,1)==Page::Svitlobot);
  failed += check("SvitloBot never claims the alert bit",visibleScreens(256|128)==256);
  failed += check("SvitloBot and rotating alert",screenAt(256|128,0)==Page::Alert && screenAt(256|128,1)==Page::Svitlobot);
  failed += check("alert screen has its own bit (128)", pageBit(Page::Alert) == kAlertPageMask);
  failed += check("alert bit is not a saved screen", visibleScreens(kScreens | kAlertPageMask) == kScreens);
  failed += check("alert bit alone still shows the clock",
                  visibleScreens(kAlertPageMask) == kTimePageMask);
  failed += check("alert bit is free of other screens", (kPageMask & kAlertPageMask) == 0);
  failed += check("alert screen is counted", screenCount(kScreens | kAlertPageMask) == 4);
  failed += check("alert screen is last", screenAt(kScreens | kAlertPageMask, 3) == Page::Alert);
  failed += check("status name of the alert screen", pageName(Page::Alert)[0] == 'a');
  return failed;
}

// Which settings add the alert screen.
int testMask() {
  int failed = 0;
  failed += check("old settings: no alert screen added",
                  rotationScreens(kScreens, Alert::Active, false, false) == kScreens);
  failed += check("priority on: nothing added",
                  rotationScreens(kScreens, Alert::Active, true, true) == kScreens);
  failed += check("active alert: added",
                  rotationScreens(kScreens, Alert::Active, false, true) & kAlertPageMask);
  failed += check("old alert data (no network): still added",
                  rotationScreens(kScreens, Alert::StaleActive, false, true) & kAlertPageMask);
  failed += check("all-clear: not added",
                  rotationScreens(kScreens, Alert::Clear, false, true) == kScreens);
  failed += check("nothing known: not added",
                  rotationScreens(kScreens, Alert::Unknown, false, true) == kScreens);
  return failed;
}

// The 60-second cycle of the proposal: clock, weather, power, alert.
int testCycle() {
  Rotation r;
  const Page want[] = {Page::Time, Page::Weather, Page::Power, Page::Alert, Page::Time};
  bool ok = true;
  for (uint32_t i = 0; i < 5; ++i) ok &= step(r, i * kStep, Alert::Active, false, true) == want[i];
  return check("cycle: clock, weather, power, alert, clock", ok);
}

// The alert coming and going does not move the other screens.
int testStartAndEnd() {
  int failed = 0;
  Rotation r;
  step(r, 0, Alert::Clear, false, true);
  failed += check("alert start keeps the current screen",
                  step(r, kStep, Alert::Active, false, true) == Page::Weather &&
                  step(r, kStep + 1000, Alert::Active, false, true) == Page::Weather);
  step(r, 2 * kStep, Alert::Active, false, true);
  failed += check("alert screen comes after power",
                  step(r, 3 * kStep, Alert::Active, false, true) == Page::Alert);
  failed += check("all-clear on alert screen: clock at once",
                  step(r, 3 * kStep + 500, Alert::Clear, false, true) == Page::Time);
  failed += check("clock then stays its full time",
                  step(r, 4 * kStep + 400, Alert::Clear, false, true) == Page::Time &&
                  step(r, 4 * kStep + 500, Alert::Clear, false, true) == Page::Weather);
  Rotation q;
  step(q, 0, Alert::Active, false, true);
  step(q, kStep, Alert::Active, false, true);
  failed += check("all-clear on another screen keeps it",
                  step(q, kStep + 10, Alert::Clear, false, true) == Page::Weather);
  return failed;
}

// The owner switches the priority screen on and off during an alert.
int testPrioritySwitch() {
  int failed = 0;
  Rotation r;
  step(r, 0, Alert::Active, false, true);
  step(r, kStep, Alert::Active, false, true);
  failed += check("priority switched on: alert at once",
                  step(r, kStep + 10, Alert::Active, true, true) == Page::Alert &&
                  step(r, 5 * kStep, Alert::Active, true, true) == Page::Alert);
  failed += check("priority switched off: rotation from the clock",
                  step(r, 5 * kStep + 10, Alert::Active, false, true) == Page::Time);
  Rotation old;
  failed += check("old settings: priority alert as before",
                  step(old, 0, Alert::Active, true, false) == Page::Alert);
  Rotation plain;
  bool noAlert = true;
  for (uint32_t i = 0; i < 8; ++i) noAlert &= step(plain, i * kStep, Alert::Active, false, false) != Page::Alert;
  failed += check("rotation without alert screen never shows it", noAlert);
  return failed;
}

// A 24-hour alert, checked every second: a quarter of the time on the
// alert screen, and millis() going past its largest value on the way.
int testLongAlert() {
  int failed = 0;
  Rotation r;
  const uint32_t start = 0xFFFFFFFFu - 3600u * 1000u;  // overflows after 1 hour
  uint32_t alertSec = 0;
  const uint32_t daySec = 24u * 3600u;
  for (uint32_t s = 0; s < daySec; ++s)
    if (step(r, start + s * 1000u, s % 7 ? Alert::Active : Alert::StaleActive, false, true) == Page::Alert)
      ++alertSec;
  failed += check("24 h alert: alert screen 25% of the time", alertSec == daySec / 4);
  return failed;
}

}  // namespace

// A screen asked from the web page (/api/screen) is shown at once and gets
// a full turn; a switched-off screen and the alert takeover are refused.
static int testShowPage() {
  int failed = 0;
  Rotation r;
  r.update(0, kScreens, kSec, false);
  failed += check("show: asked screen is shown", r.show(1000, kScreens, Page::Power) &&
                  r.update(1001, kScreens, kSec, false) == Page::Power);
  failed += check("show: it keeps a full turn",
                  r.update(1000 + kStep - 1, kScreens, kSec, false) == Page::Power);
  failed += check("show: then the rotation goes on",
                  r.update(1000 + kStep, kScreens, kSec, false) == Page::Time);
  failed += check("show: a switched-off screen is refused",
                  !r.show(1000 + kStep, kScreens, Page::Currency));
  r.update(40000, kScreens, kSec, true);   // a priority alert takes over
  failed += check("show: refused during an alert", !r.show(40001, kScreens, Page::Weather));
  Rotation fresh;
  failed += check("show: refused before the first update", !fresh.show(0, kScreens, Page::Time));
  Page page = Page::Time;
  failed += check("name: weather", pageByName("weather", page) && page == Page::Weather);
  failed += check("name: svitlobot", pageByName("svitlobot", page) && page == Page::Svitlobot);
  failed += check("name: alert is not a screen to ask for", !pageByName("alert", page));
  failed += check("name: unknown and empty", !pageByName("weath", page) && !pageByName("", page));
  return failed;
}

int main() {
  int failed = testBits() + testMask() + testCycle() + testStartAndEnd() +
               testPrioritySwitch() + testLongAlert() + testShowPage();
  std::printf("%s\n", failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
  return failed ? 1 : 0;
}
