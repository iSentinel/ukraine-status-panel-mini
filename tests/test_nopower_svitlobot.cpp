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
  // The second weather place (10) sits right after the weather (1), so the
  // SvitloBot id is one slot later in the default order.
  assert(screenId(kDefaultScreenOrder, 8) == 8);
  std::puts("PASS: nopower excludes SvitloBot from active screens and API names");
}
