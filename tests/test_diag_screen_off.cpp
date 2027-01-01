// A build without the diagnostics screen (USP_MINI_DIAG_SCREEN=0, F05):
// the screen cannot be asked for by name, never shows, and a rotation of
// only that screen falls back to the clock. The settings still keep the
// owner's choice, so an update to a build with the screen shows it again
// (the settings code itself: test_settings_diag_off.cpp).
#define USP_MINI_DIAG_SCREEN 0
#include <cassert>
#include <cstdio>
#include <cstring>
#include "MiniRotation.h"

int main() {
  using namespace uspmini;
  Page page = Page::Time;
  // "Show now" from the web page: the name is unknown in this build.
  assert(!pageByName("diag", page) && page == Page::Time);
  // Its name stays in the saved list, for an update to another build.
  assert(strcmp(pageName(Page::Diag), "diag") == 0);
  // Only the diagnostics screen chosen: the clock is shown instead.
  assert(visibleScreens(kDiagPageMask) == kTimePageMask);
  assert(visibleScreens(kWeatherPageMask | kDiagPageMask) == kWeatherPageMask);
  Rotation r;
  assert(r.update(0, kDiagPageMask, 5, false) == Page::Time);
  assert(!r.show(100, visibleScreens(kDiagPageMask), Page::Diag));
  // The settings keep the bit.
  assert(savedScreens(kDiagPageMask) == kDiagPageMask);
  std::puts("PASS: build without the diagnostics screen: not asked for, clock fallback, choice kept");
}
