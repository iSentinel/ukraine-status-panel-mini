// Compile-time no-power screen compatibility; stable screen IDs are retained.
#define USP_MINI_POWER 0
#include <cassert>
#include <cstdio>
#include "MiniRotation.h"

int main() {
  using namespace uspmini;
  assert(visibleScreens(kSvitlobotPageMask) == kTimePageMask);
  assert(visibleScreens(kWeatherPageMask | kSvitlobotPageMask) == kWeatherPageMask);
  Page page = Page::Time;
  assert(!pageByName("svitlobot", page));
  assert(pageByName("weather", page) && page == Page::Weather);
  // The world clock (11) sits right after the clock (0) and the second
  // weather place (10) right after the weather (1), so the SvitloBot id is
  // two slots later in the default order.
  assert(screenId(kDefaultScreenOrder, 9) == 8);
  std::puts("PASS: nopower excludes SvitloBot from active screens and API names");
}
